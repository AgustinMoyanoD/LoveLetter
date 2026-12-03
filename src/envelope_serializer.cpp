#include "envelope_serializer.hpp"

#include <algorithm>
#include <limits>

namespace envelope_serializer {

namespace {

void writeU8(std::vector<uint8_t>& buf, uint8_t v) {
    buf.push_back(v);
}

void writeU16(std::vector<uint8_t>& buf, uint16_t v) {
    buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    buf.push_back(static_cast<uint8_t>(v & 0xFFu));
}

void writeU32(std::vector<uint8_t>& buf, uint32_t v) {
    buf.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
    buf.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
    buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
    buf.push_back(static_cast<uint8_t>(v & 0xFFu));
}

void writeI32(std::vector<uint8_t>& buf, int32_t v) {
    writeU32(buf, static_cast<uint32_t>(v));
}

void writeString(std::vector<uint8_t>& buf, const std::string& s) {
    const size_t clampedLen = std::min(s.size(), static_cast<size_t>(std::numeric_limits<uint16_t>::max()));
    writeU16(buf, static_cast<uint16_t>(clampedLen));
    buf.insert(buf.end(), s.begin(), s.begin() + static_cast<std::ptrdiff_t>(clampedLen));
}

void writeHeader(std::vector<uint8_t>& buf, uint8_t packetType) {
    writeU8(buf, MAGIC_0);
    writeU8(buf, MAGIC_1);
    writeU8(buf, PROTOCOL_VERSION);
    writeU8(buf, packetType);
}

} // namespace

std::vector<uint8_t> serializePairing(const std::string& sessionCode, const std::string& mailboxId) {
    std::vector<uint8_t> buf;
    buf.reserve(8 + sessionCode.size() + mailboxId.size());
    writeHeader(buf, TYPE_PAIRING);
    writeString(buf, sessionCode);
    writeString(buf, mailboxId);
    return buf;
}

std::vector<uint8_t> serializeEnvelope(const Envelope& env) {
    const Letter& letter = env.getLetter();
    const int stickerCount = std::clamp(letter.getStickerCount(), 0, Letter::MAX_STICKERS);

    std::vector<uint8_t> buf;
    buf.reserve(48 + env.getSender().size() + env.getRecipientId().size() + letter.getText().size());

    writeHeader(buf, TYPE_ENVELOPE);
    writeString(buf, env.getSender());
    writeString(buf, env.getRecipientId());
    writeU32(buf, env.getColor());
    writeI32(buf, static_cast<int32_t>(env.getSealStyle()));

    writeString(buf, letter.getText());
    writeI32(buf, static_cast<int32_t>(letter.getFont()));
    writeU32(buf, letter.getPaperColor());
    writeU32(buf, letter.getFontColor());
    writeU8(buf, static_cast<uint8_t>(stickerCount));

    for (int i = 0; i < stickerCount; ++i) {
        const Sticker st = letter.getSticker(i);
        writeI32(buf, static_cast<int32_t>(st.id));
        writeI32(buf, static_cast<int32_t>(st.x));
        writeI32(buf, static_cast<int32_t>(st.y));
    }

    return buf;
}

} // namespace envelope_serializer
