#include "letter.hpp"

namespace {

size_t utf8CharLength(unsigned char lead) {
    if ((lead & 0x80u) == 0) {
        return 1;
    }
    if ((lead & 0xE0u) == 0xC0u) {
        return 2;
    }
    if ((lead & 0xF0u) == 0xE0u) {
        return 3;
    }
    if ((lead & 0xF8u) == 0xF0u) {
        return 4;
    }
    return 1;
}

std::string enforceLimits(const std::string& input) {
    std::string out;
    out.reserve(input.size());

    size_t chars = 0;
    int lineBreaks = 0;

    for (size_t i = 0; i < input.size() && chars < Letter::MAX_CHARS;) {
        const unsigned char c = static_cast<unsigned char>(input[i]);

        if (c == '\r') {
            if (i + 1 < input.size() && input[i + 1] == '\n') {
                if (lineBreaks < Letter::MAX_LINE_BREAKS) {
                    out += "\r\n";
                    ++lineBreaks;
                    ++chars;
                }
                i += 2;
                continue;
            }
            ++i;
            continue;
        }

        if (c == '\n') {
            if (lineBreaks < Letter::MAX_LINE_BREAKS) {
                out.push_back('\n');
                ++lineBreaks;
                ++chars;
            }
            ++i;
            continue;
        }

        size_t len = utf8CharLength(c);
        if (i + len > input.size()) {
            len = input.size() - i;
        }
        out.append(input, i, len);
        ++chars;
        i += len;
    }

    return out;
}

} // namespace

void Letter::setText(const std::string& full_msg) {
    msg = enforceLimits(full_msg);
}

void Letter::appendText(const std::string& new_msg) {
    msg = enforceLimits(msg + new_msg);
}

bool Letter::addSticker(int id, int x, int y) {
    if (id <= 0 || aux_sticker >= MAX_STICKERS) {
        return false;
    }
    stickers[aux_sticker] = {id, x, y};
    aux_sticker++;
    return true;
}

bool Letter::removeLastSticker() {
    if (aux_sticker <= 0) {
        return false;
    }
    aux_sticker--;
    stickers[aux_sticker] = {0, 0, 0};
    return true;
}

bool Letter::removeStickerAt(int index) {
    if (index < 0 || index >= aux_sticker) {
        return false;
    }
    for (int i = index; i < aux_sticker - 1; ++i) {
        stickers[i] = stickers[i + 1];
    }
    aux_sticker--;
    stickers[aux_sticker] = {0, 0, 0};
    return true;
}

void Letter::clearStickers() {
    for (int i = 0; i < aux_sticker; ++i) {
        stickers[i] = {0, 0, 0};
    }
    aux_sticker = 0;
}

void Letter::setPaperColor(uint32_t new_color) {
    paper_color = new_color;
}

void Letter::setFontColor(uint32_t new_color) {
    font_color = new_color;
}

void Letter::setFont(int new_font) {
    font = new_font;
}

void Letter::clean() {
    msg.clear();
    font = 0;
    paper_color = 0xFFEDE8D0;
    font_color = 0xFF8B6247;
    clearStickers();
}

const std::string& Letter::getText() const {
    return msg;
}

int Letter::getFont() const {
    return font;
}

uint32_t Letter::getPaperColor() const {
    return paper_color;
}

uint32_t Letter::getFontColor() const {
    return font_color;
}

int Letter::getStickerCount() const {
    return aux_sticker;
}

Sticker Letter::getSticker(int index) const {
    if (index < 0 || index >= aux_sticker) {
        return {0, 0, 0};
    }
    return stickers[index];
}
