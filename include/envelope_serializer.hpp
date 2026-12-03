#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "envelope.hpp"

namespace envelope_serializer {

constexpr uint8_t MAGIC_0 = 'L';
constexpr uint8_t MAGIC_1 = 'L';
constexpr uint8_t PROTOCOL_VERSION = 1;
constexpr uint8_t TYPE_PAIRING = 0x01;
constexpr uint8_t TYPE_ENVELOPE = 0x02;

// Serializa el paquete mínimo inicial de emparejamiento (código de 4 letras + ID de buzón).
std::vector<uint8_t> serializePairing(const std::string& sessionCode, const std::string& mailboxId);

// Serializa un Envelope completo (remitente, destinatario, estilos y su Letter + Stickers).
std::vector<uint8_t> serializeEnvelope(const Envelope& env);

} // namespace envelope_serializer
