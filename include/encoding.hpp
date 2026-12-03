#pragma once

#include <string>

namespace encoding {

// Convierte una cadena UTF-8 a UTF-16 (std::wstring) para Win32 API y GDI+
std::wstring utf8ToWide(const std::string& utf8);

// Convierte una cadena UTF-16 (std::wstring) a UTF-8 (std::string)
std::string wideToUtf8(const std::wstring& wide);

} // namespace encoding
