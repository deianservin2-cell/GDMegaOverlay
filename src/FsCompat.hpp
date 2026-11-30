#pragma once

#include <filesystem>
#include <type_traits>

// Geode 6 devuelve asp::fs::Path en Mod::getSaveDir(), getResourcesDir(), etc.
// Este helper lo convierte a std::filesystem::path para usarlo con ifstream/ofstream/copy.
template <class P>
inline std::filesystem::path toFs(P const& p)
{
	if constexpr (std::is_convertible_v<P const&, std::filesystem::path>)
		return p;
	else if constexpr (requires { p.wstring(); })
		return std::filesystem::path(p.wstring());
	else if constexpr (requires { p.native(); })
		return std::filesystem::path(p.native());
	else
		return std::filesystem::path(p.string());
}
