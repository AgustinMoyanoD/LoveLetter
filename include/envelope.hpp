#pragma once

#include <cstdint>
#include <string>
#include "letter.hpp"

class Envelope {
private:
    std::string tx;                      // Remitente (UTF-8)
    std::string rx_id;                   // ID del Mailbox destinatario
    uint32_t env_color = 0xFFFFD1DC;     // Color del sobre: rosa pastel (ARGB)
    int seal_style = 0;                  // Estilo de sello o estampilla
    Letter letter;                       // Carta contenida adentro

public:
    // --- Setters ---
    void setSender(const std::string& sender);
    void setRecipientId(const std::string& id);
    void setColor(uint32_t new_color);
    void setSealStyle(int style);

    // --- Getters ---
    const std::string& getSender() const;
    const std::string& getRecipientId() const;
    uint32_t getColor() const;
    int getSealStyle() const;

    // Acceso a la carta interna
    Letter& getLetter();
    const Letter& getLetter() const;

    void clean();
};
