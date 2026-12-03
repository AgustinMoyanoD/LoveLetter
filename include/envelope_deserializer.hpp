#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "envelope.hpp"

namespace envelope_deserializer {

enum class PacketType : uint8_t {
    Unknown = 0,
    Pairing = 1,
    Envelope = 2
};

struct PairingPacket {
    std::string sessionCode;
    std::string mailboxId;
};

// Inspecciona la cabecera del paquete sin reconstruir el contenido completo.
PacketType peekPacketType(const std::vector<uint8_t>& data);

// Reconstruye un paquete mínimo de emparejamiento desde bytes recibidos.
bool deserializePairing(const std::vector<uint8_t>& data, PairingPacket& outPairing);

// Reconstruye un Envelope completo (y su Letter + Stickers) desde bytes recibidos.
bool deserializeEnvelope(const std::vector<uint8_t>& data, Envelope& outEnvelope);

} // namespace envelope_deserializer
