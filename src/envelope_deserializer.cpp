#include "envelope_deserializer.hpp"

#include "envelope_serializer.hpp"

namespace envelope_deserializer {

namespace {

bool readU8(const std::vector<uint8_t>& buf, size_t& offset, uint8_t& out) {
    if (offset + 1 > buf.size()) {
        return false;
    }
    out = buf[offset];
    offset += 1;
    return true;
}

bool readU16(const std::vector<uint8_t>& buf, size_t& offset, uint16_t& out) {
    if (offset + 2 > buf.size()) {
        return false;
    }
    out = static_cast<uint16_t>((static_cast<uint16_t>(buf[offset]) << 8) | static_cast<uint16_t>(buf[offset + 1]));
    offset += 2;
    return true;
}

bool readU32(const std::vector<uint8_t>& buf, size_t& offset, uint32_t& out) {
    if (offset + 4 > buf.size()) {
        return false;
    }
    out = (static_cast<uint32_t>(buf[offset]) << 24) |
          (static_cast<uint32_t>(buf[offset + 1]) << 16) |
          (static_cast<uint32_t>(buf[offset + 2]) << 8) |
          static_cast<uint32_t>(buf[offset + 3]);
    offset += 4;
    return true;
}

bool readI32(const std::vector<uint8_t>& buf, size_t& offset, int32_t& out) {
    uint32_t raw = 0;
    if (!readU32(buf, offset, raw)) {
        return false;
    }
    out = static_cast<int32_t>(raw);
    return true;
}

bool readString(const std::vector<uint8_t>& buf, size_t& offset, std::string& out, uint16_t maxAllowed = 4096) {
    uint16_t len = 0;
    if (!readU16(buf, offset, len) || len > maxAllowed) {
        return false;
    }
    if (offset + static_cast<size_t>(len) > buf.size()) {
        return false;
    }
    out.assign(reinterpret_cast<const char*>(buf.data() + offset), static_cast<size_t>(len));
    offset += static_cast<size_t>(len);
    return true;
}

bool validateHeader(const std::vector<uint8_t>& buf, uint8_t expectedType, size_t& offset) {
    offset = 0;
    uint8_t m0 = 0;
    uint8_t m1 = 0;
    uint8_t ver = 0;
    uint8_t type = 0;
    if (!readU8(buf, offset, m0) || !readU8(buf, offset, m1) || !readU8(buf, offset, ver) || !readU8(buf, offset, type)) {
        return false;
    }
    return m0 == envelope_serializer::MAGIC_0 &&
           m1 == envelope_serializer::MAGIC_1 &&
           ver == envelope_serializer::PROTOCOL_VERSION &&
           type == expectedType;
}

} // namespace

PacketType peekPacketType(const std::vector<uint8_t>& data) {
    if (data.size() < 4) {
        return PacketType::Unknown;
    }
    if (data[0] != envelope_serializer::MAGIC_0 ||
        data[1] != envelope_serializer::MAGIC_1 ||
        data[2] != envelope_serializer::PROTOCOL_VERSION) {
        return PacketType::Unknown;
    }
    if (data[3] == envelope_serializer::TYPE_PAIRING) {
        return PacketType::Pairing;
    }
    if (data[3] == envelope_serializer::TYPE_ENVELOPE) {
        return PacketType::Envelope;
    }
    return PacketType::Unknown;
}

bool deserializePairing(const std::vector<uint8_t>& data, PairingPacket& outPairing) {
    size_t offset = 0;
    if (!validateHeader(data, envelope_serializer::TYPE_PAIRING, offset)) {
        return false;
    }

    PairingPacket tmp;
    if (!readString(data, offset, tmp.sessionCode, 16) ||
        !readString(data, offset, tmp.mailboxId, 128)) {
        return false;
    }
    if (offset != data.size()) {
        return false;
    }

    outPairing = std::move(tmp);
    return true;
}

bool deserializeEnvelope(const std::vector<uint8_t>& data, Envelope& outEnvelope) {
    size_t offset = 0;
    if (!validateHeader(data, envelope_serializer::TYPE_ENVELOPE, offset)) {
        return false;
    }

    Envelope tmp;
    tmp.clean();

    std::string sender;
    std::string recipientId;
    uint32_t envColor = 0;
    int32_t sealStyle = 0;

    std::string letterText;
    int32_t fontId = 0;
    uint32_t paperColor = 0;
    uint32_t fontColor = 0;
    uint8_t stickerCount = 0;

    if (!readString(data, offset, sender, 256) ||
        !readString(data, offset, recipientId, 128) ||
        !readU32(data, offset, envColor) ||
        !readI32(data, offset, sealStyle) ||
        !readString(data, offset, letterText, 2048) ||
        !readI32(data, offset, fontId) ||
        !readU32(data, offset, paperColor) ||
        !readU32(data, offset, fontColor) ||
        !readU8(data, offset, stickerCount)) {
        return false;
    }

    if (stickerCount > Letter::MAX_STICKERS) {
        return false;
    }

    tmp.setSender(sender);
    tmp.setRecipientId(recipientId);
    tmp.setColor(envColor);
    tmp.setSealStyle(static_cast<int>(sealStyle));

    Letter& letter = tmp.getLetter();
    letter.setText(letterText);
    letter.setFont(static_cast<int>(fontId));
    letter.setPaperColor(paperColor);
    letter.setFontColor(fontColor);

    for (uint8_t i = 0; i < stickerCount; ++i) {
        int32_t id = 0;
        int32_t x = 0;
        int32_t y = 0;
        if (!readI32(data, offset, id) || !readI32(data, offset, x) || !readI32(data, offset, y)) {
            return false;
        }
        letter.addSticker(static_cast<int>(id), static_cast<int>(x), static_cast<int>(y));
    }

    if (offset != data.size()) {
        return false;
    }

    outEnvelope = std::move(tmp);
    return true;
}

} // namespace envelope_deserializer
