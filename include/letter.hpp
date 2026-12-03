#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

struct Sticker {
    int id = 0; // 0 = vacío; IDs válidos comienzan en 1
    int x = 0;  // Posición X relativa al lienzo lógico de la hoja
    int y = 0;  // Posición Y relativa al lienzo lógico de la hoja
};

class Letter {
public:
    static constexpr int MAX_STICKERS = 5;
    static constexpr size_t MAX_CHARS = 240;
    static constexpr int MAX_LINE_BREAKS = 8;
    static constexpr int LOGICAL_WIDTH = 400;
    static constexpr int LOGICAL_HEIGHT = 550;

private:
    std::string msg;
    int font = 0;
    uint32_t paper_color = 0xFFEDE8D0; // Crema / pergamino por defecto (ARGB)
    uint32_t font_color = 0xFF8B6247;  // Marrón por defecto (ARGB)

    Sticker stickers[MAX_STICKERS];
    int aux_sticker = 0;

public:
    // --- Setters / Modificadores ---
    void setText(const std::string& full_msg);
    void appendText(const std::string& new_msg);

    bool addSticker(int id, int x, int y);
    bool removeLastSticker();
    bool removeStickerAt(int index);
    void clearStickers();

    void setPaperColor(uint32_t new_color);
    void setFontColor(uint32_t new_color);
    void setFont(int new_font);
    void clean();

    // --- Getters ---
    const std::string& getText() const;
    int getFont() const;
    uint32_t getPaperColor() const;
    uint32_t getFontColor() const;
    int getStickerCount() const;
    Sticker getSticker(int index) const;
};
