#include <mutex>
#include <vector>

#include "editor.hpp"
#include "editor_view.hpp"
#include "lan_transport.hpp"
#include "letter_reader_view.hpp"
#include "mailbox.hpp"
#include "mailbox_view.hpp"
#include "p2p_session.hpp"
#include "pairing_view.hpp"
#include "profile_storage.hpp"
#include "single_instance.hpp"

int main() {
    void* instanceHandle = single_instance::acquire();
    if (!instanceHandle) {
        return 0;
    }

    const std::string localId = profile_storage::loadOrCreateMailboxId();
    Mailbox mailbox("Usuario", localId);
    P2PSession session(localId);

    const std::string initialCode = profile_storage::generateSessionCode();
    std::string chosenCode;
    {
        PairingView pairingView(initialCode);
        if (!pairingView.runAndGetCode(chosenCode)) {
            single_instance::release(instanceHandle);
            return 0;
        }
    }

    session.beginPairing(chosenCode);

    LanTransport transport(session);
    transport.start([&mailbox](const Envelope& env) {
        mailbox.receive(env);
    });

    std::mutex outboxMutex;
    std::vector<Envelope> outbox;

    auto flushOutbox = [&]() {
        if (!transport.isConnected()) {
            return;
        }
        std::lock_guard<std::mutex> lock(outboxMutex);
        for (auto it = outbox.begin(); it != outbox.end();) {
            Envelope outgoing = *it;
            outgoing.setRecipientId(session.getPeerMailboxId());
            if (transport.sendEnvelope(outgoing)) {
                it = outbox.erase(it);
            } else {
                ++it;
            }
        }
    };

    bool running = true;
    bool openEditorNow = true;

    while (running) {
        flushOutbox();

        if (openEditorNow) {
            single_instance::consumeWakeSignal(instanceHandle);
            openEditorNow = false;

            bool sentLetter = false;
            {
                Editor editor;
                EditorView editorView(editor);

                editor.setOnOpenCallback([&editor, &editorView, &session]() {
                    if (!session.getPeerMailboxId().empty()) {
                        editor.setRecipientId(session.getPeerMailboxId());
                    }
                    editorView.show();
                });
                editor.setOnCloseCallback([&editorView]() {
                    editorView.hide();
                });
                editor.setOnSendCallback([&](const Envelope& env) {
                    sentLetter = true;
                    if (transport.isConnected()) {
                        Envelope outgoing = env;
                        outgoing.setRecipientId(session.getPeerMailboxId());
                        if (!transport.sendEnvelope(outgoing)) {
                            std::lock_guard<std::mutex> lock(outboxMutex);
                            outbox.push_back(env);
                        }
                    } else {
                        std::lock_guard<std::mutex> lock(outboxMutex);
                        outbox.push_back(env);
                    }
                });

                editor.open();
                editorView.run();
            }

            flushOutbox();

            if (!sentLetter && !mailbox.hasPending()) {
                std::lock_guard<std::mutex> lock(outboxMutex);
                if (outbox.empty()) {
                    running = false;
                }
            }
            continue;
        }

        if (single_instance::consumeWakeSignal(instanceHandle)) {
            openEditorNow = true;
            continue;
        }

        if (mailbox.hasPending()) {
            Envelope selectedEnvelope;
            bool opened = false;
            bool wakeRequested = false;
            {
                MailboxView mailboxView(mailbox);
                opened = mailboxView.runAndSelectNext(selectedEnvelope, [instanceHandle, &wakeRequested, &flushOutbox]() {
                    flushOutbox();
                    if (single_instance::consumeWakeSignal(instanceHandle)) {
                        wakeRequested = true;
                        return true;
                    }
                    return false;
                });
            }

            if (opened) {
                LetterReaderView readerView(selectedEnvelope);
                readerView.run();
            } else if (wakeRequested) {
                openEditorNow = true;
            } else if (single_instance::waitForWakeSignal(instanceHandle, 120)) {
                openEditorNow = true;
            }
        } else {
            if (single_instance::waitForWakeSignal(instanceHandle, 120)) {
                openEditorNow = true;
            }
        }
    }

    transport.stop();
    single_instance::release(instanceHandle);
    return 0;
}
