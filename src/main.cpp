#include <atomic>
#include <mutex>
#include <string>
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
#include "tray_icon.hpp"
#include "ws_transport.hpp"

int main() {
    void* instanceHandle = single_instance::acquire();
    if (!instanceHandle) {
        return 0;
    }

    const std::string localId = profile_storage::loadOrCreateMailboxId();
    const std::string serverUrl = profile_storage::loadServerUrl();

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

    const bool useWebSocket = !serverUrl.empty();
    LanTransport lanTransport(session);
    WsTransport wsTransport(session);

    auto onEnvelopeReceived = [&mailbox](const Envelope& env) {
        mailbox.receive(env);
    };

    if (useWebSocket) {
        wsTransport.start(serverUrl, onEnvelopeReceived);
    } else {
        lanTransport.start(onEnvelopeReceived);
    }

    auto isTransportConnected = [&]() {
        return useWebSocket ? wsTransport.isConnected() : lanTransport.isConnected();
    };
    auto sendViaTransport = [&](const Envelope& env) {
        return useWebSocket ? wsTransport.sendEnvelope(env) : lanTransport.sendEnvelope(env);
    };

    std::atomic<bool> exitRequested{false};
    TrayIcon tray;

    auto updateTrayStatus = [&](SessionState st) {
        if (st == SessionState::Connected) {
            tray.setStatusText("Conectado (" + chosenCode + ")");
        } else if (st == SessionState::Connecting) {
            tray.setStatusText("Conectando (" + chosenCode + ")...");
        } else {
            tray.setStatusText("Esperando par (" + chosenCode + ")...");
        }
    };

    session.setOnStateChangedCallback([&](SessionState st) {
        updateTrayStatus(st);
    });

    tray.start(
        [instanceHandle]() {
            single_instance::signalWake(instanceHandle);
        },
        [&exitRequested, instanceHandle]() {
            exitRequested.store(true);
            single_instance::signalWake(instanceHandle);
        }
    );
    updateTrayStatus(session.getState());

    std::mutex outboxMutex;
    std::vector<Envelope> outbox;

    auto flushOutbox = [&]() {
        if (!isTransportConnected()) {
            return;
        }
        std::lock_guard<std::mutex> lock(outboxMutex);
        for (auto it = outbox.begin(); it != outbox.end();) {
            Envelope outgoing = *it;
            outgoing.setRecipientId(session.getPeerMailboxId());
            if (sendViaTransport(outgoing)) {
                it = outbox.erase(it);
            } else {
                ++it;
            }
        }
    };

    bool openEditorNow = false;

    while (!exitRequested.load()) {
        flushOutbox();

        if (openEditorNow) {
            single_instance::consumeWakeSignal(instanceHandle);
            openEditorNow = false;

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
                    if (isTransportConnected()) {
                        Envelope outgoing = env;
                        outgoing.setRecipientId(session.getPeerMailboxId());
                        if (!sendViaTransport(outgoing)) {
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
            continue;
        }

        if (single_instance::consumeWakeSignal(instanceHandle)) {
            if (!exitRequested.load()) {
                openEditorNow = true;
            }
            continue;
        }

        if (mailbox.hasPending()) {
            Envelope selectedEnvelope;
            bool opened = false;
            bool wakeRequested = false;
            {
                MailboxView mailboxView(mailbox);
                opened = mailboxView.runAndSelectNext(selectedEnvelope, [&]() {
                    flushOutbox();
                    if (exitRequested.load()) {
                        return true;
                    }
                    if (single_instance::consumeWakeSignal(instanceHandle)) {
                        wakeRequested = true;
                        return true;
                    }
                    return false;
                });
            }

            if (exitRequested.load()) {
                break;
            }

            if (opened) {
                LetterReaderView readerView(selectedEnvelope);
                readerView.run();
            } else if (wakeRequested) {
                openEditorNow = true;
            } else if (single_instance::waitForWakeSignal(instanceHandle, 120)) {
                if (!exitRequested.load()) {
                    openEditorNow = true;
                }
            }
        } else {
            if (single_instance::waitForWakeSignal(instanceHandle, 120)) {
                if (!exitRequested.load()) {
                    openEditorNow = true;
                }
            }
        }
    }

    tray.stop();
    if (useWebSocket) {
        wsTransport.stop();
    } else {
        lanTransport.stop();
    }
    single_instance::release(instanceHandle);
    return 0;
}
