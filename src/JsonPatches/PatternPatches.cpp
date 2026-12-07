// Motor de parches por FIRMA (pattern scanning), igual que usan OpenHack y Mega Hack.
//
// En vez de una direccion fija, se busca una secuencia de bytes dentro del codigo de GeometryDash.exe
// y se parchea en el punto marcado con ^. Los patrones se escriben en res/hacks/patterns.json.
// Mientras ese archivo no tenga entradas, este codigo no hace nada.

#include "JsonPatches.h"
#include "../FsCompat.hpp"

#include <charconv>
#include <fstream>
#include <optional>
#include <set>
#include <sstream>

#include <Geode/Geode.hpp>
#include <windows.h>

using namespace geode::prelude;

namespace
{
	struct Pattern
	{
		std::vector<uint8_t> bytes;
		std::vector<uint8_t> mask; // 1 = el byte debe coincidir, 0 = comodin
		size_t patchOffset = 0;
	};

	bool parseHexByte(const std::string& token, uint8_t& out)
	{
		if (token.size() != 2)
			return false;

		unsigned int value = 0;
		auto res = std::from_chars(token.data(), token.data() + 2, value, 16);
		if (res.ec != std::errc() || res.ptr != token.data() + 2)
			return false;

		out = static_cast<uint8_t>(value);
		return true;
	}

	// Formato: bytes en hexadecimal separados por espacios. "?" o "??" = cualquier byte.
	// "^" delante de un byte (o solo) marca donde empieza el parche. Ej: "48 8B ? ? 83 F8 0A ^7C ?"
	std::optional<Pattern> parsePattern(const std::string& text)
	{
		Pattern pattern;
		std::istringstream stream(text);
		std::string token;

		while (stream >> token)
		{
			if (token[0] == '^')
			{
				pattern.patchOffset = pattern.bytes.size();
				token.erase(0, 1);
				if (token.empty())
					continue;
			}

			if (token == "?" || token == "??")
			{
				pattern.bytes.push_back(0);
				pattern.mask.push_back(0);
				continue;
			}

			uint8_t byte = 0;
			if (!parseHexByte(token, byte))
				return std::nullopt;

			pattern.bytes.push_back(byte);
			pattern.mask.push_back(1);
		}

		if (pattern.bytes.empty())
			return std::nullopt;

		return pattern;
	}

	std::optional<std::vector<uint8_t>> parseBytes(const std::string& text)
	{
		std::vector<uint8_t> out;
		std::istringstream stream(text);
		std::string token;

		while (stream >> token)
		{
			uint8_t byte = 0;
			if (!parseHexByte(token, byte))
				return std::nullopt;
			out.push_back(byte);
		}

		if (out.empty())
			return std::nullopt;

		return out;
	}

	// Busca el patron en todas las secciones ejecutables de GeometryDash.exe.
	std::vector<uintptr_t> scan(const Pattern& pattern)
	{
		std::vector<uintptr_t> results;

		auto base = reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr));
		auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
		auto nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
		auto section = IMAGE_FIRST_SECTION(nt);

		const size_t length = pattern.bytes.size();

		// primer byte que no es comodin, para saltar rapido
		size_t first = 0;
		while (first < length && !pattern.mask[first])
			first++;
		if (first == length)
			return results;

		for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; i++, section++)
		{
			if (!(section->Characteristics & IMAGE_SCN_MEM_EXECUTE))
				continue;

			auto start = reinterpret_cast<const uint8_t*>(base + section->VirtualAddress);
			size_t size = section->Misc.VirtualSize;

			if (size < length)
				continue;

			size_t last = size - length;

			for (size_t offset = 0; offset <= last; offset++)
			{
				if (start[offset + first] != pattern.bytes[first])
					continue;

				bool match = true;
				for (size_t j = 0; j < length; j++)
				{
					if (pattern.mask[j] && start[offset + j] != pattern.bytes[j])
					{
						match = false;
						break;
					}
				}

				if (match)
					results.push_back(reinterpret_cast<uintptr_t>(start + offset) + pattern.patchOffset);
			}
		}

		return results;
	}

	JsonPatches::patch_group_type* findGroup(const std::string& name)
	{
		for (auto group : { &JsonPatches::bypass, &JsonPatches::creator, &JsonPatches::global, &JsonPatches::level, &JsonPatches::player })
		{
			if (group->contains(name))
				return group;
		}

		return nullptr;
	}
}

void JsonPatches::loadPatternPatches()
{
	auto path = toFs(Mod::get()->getResourcesDir() / "patterns.json");

	std::ifstream file(path);
	if (!file)
		return;

	nlohmann::json json = nlohmann::json::parse(file, nullptr, false);
	if (json.is_discarded() || !json.contains("patterns") || !json["patterns"].is_array())
	{
		log::error("PatternPatches: patterns.json no tiene un formato valido");
		return;
	}

	const auto base = reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr));

	// nombre del hack -> parches creados (todos o ninguno)
	std::map<std::string, std::vector<geode::Patch*>> created;
	std::set<std::string> failed;

	for (const auto& entry : json["patterns"])
	{
		if (!entry.contains("name") || !entry.contains("pattern") || !entry.contains("patch"))
			continue;

		std::string name = entry["name"].get<std::string>();

		if (failed.contains(name))
			continue;

		if (!findGroup(name))
		{
			log::error("PatternPatches: '{}' no existe en los json de hacks", name);
			failed.insert(name);
			continue;
		}

		auto pattern = parsePattern(entry["pattern"].get<std::string>());
		auto patchBytes = parseBytes(entry["patch"].get<std::string>());

		if (!pattern || !patchBytes)
		{
			log::error("PatternPatches: '{}' tiene un patron o un parche mal escrito", name);
			failed.insert(name);
			continue;
		}

		auto matches = scan(*pattern);
		int occurrence = entry.value("occurrence", -1); // -1 = debe haber exactamente una coincidencia

		uintptr_t address = 0;

		if (occurrence < 0)
		{
			if (matches.size() != 1)
			{
				log::error("PatternPatches: '{}' encontro {} coincidencias (se esperaba 1). Ajusta el patron o usa \"occurrence\".", name, matches.size());
				failed.insert(name);
				continue;
			}
			address = matches[0];
		}
		else
		{
			if (static_cast<size_t>(occurrence) >= matches.size())
			{
				log::error("PatternPatches: '{}' no tiene la coincidencia numero {}", name, occurrence);
				failed.insert(name);
				continue;
			}
			address = matches[occurrence];
		}

		auto result = Mod::get()->patch(reinterpret_cast<void*>(address), *patchBytes);
		if (result.isErr())
		{
			log::error("PatternPatches: no se pudo parchear '{}'", name);
			failed.insert(name);
			continue;
		}

		auto patch = result.unwrap();
		(void)patch->disable();
		created[name].push_back(patch);

		log::info("PatternPatches: '{}' -> GeometryDash.exe+0x{:X}", name, address - base);
	}

	for (auto& [name, patches] : created)
	{
		// si algun parche del mismo hack fallo, no se deja ninguno activo
		if (failed.contains(name))
		{
			for (auto patch : patches)
				(void)patch->disable();
			continue;
		}

		auto group = findGroup(name);
		if (!group)
			continue;

		auto& hack = group->at(name);
		hack.patches = patches;
		hack.implemented = true;

		togglePatch(*group, name);
	}
}
