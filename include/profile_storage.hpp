#pragma once

#include <string>

namespace profile_storage {

// Carga la ID persistente del buzón desde %APPDATA%\LoveLetter\profile.cfg,
// o crea la carpeta y genera una nueva ID persistente si no existe.
std::string loadOrCreateMailboxId();

// Genera un código efímero de 4 letras mayúsculas (A-Z) para emparejar sesión.
std::string generateSessionCode();

// Lee server_url=ws://... o wss://... desde %APPDATA%\LoveLetter\profile.cfg (vacío si no existe).
std::string loadServerUrl();

} // namespace profile_storage
