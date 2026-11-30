#pragma once

#include <filesystem>

// Geode 6 ya no trae ghc::filesystem; usamos std::filesystem con el mismo nombre.
namespace ghc {
    namespace filesystem = std::filesystem;
}
