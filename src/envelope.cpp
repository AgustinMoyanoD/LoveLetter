#include "envelope.hpp"

void Envelope::setSender(const std::string& sender) {
    tx = sender;
}

void Envelope::setRecipientId(const std::string& id) {
    rx_id = id;
}

void Envelope::setColor(uint32_t new_color) {
    env_color = new_color;
}

void Envelope::setSealStyle(int style) {
    seal_style = style;
}

const std::string& Envelope::getSender() const {
    return tx;
}

const std::string& Envelope::getRecipientId() const {
    return rx_id;
}

uint32_t Envelope::getColor() const {
    return env_color;
}

int Envelope::getSealStyle() const {
    return seal_style;
}

Letter& Envelope::getLetter() {
    return letter;
}

const Letter& Envelope::getLetter() const {
    return letter;
}

void Envelope::clean() {
    tx.clear();
    rx_id.clear();
    env_color = 0xFFFFD1DC;
    seal_style = 0;
    letter.clean();
}
