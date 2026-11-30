#include "GUI.h"
#include <Geode/Geode.hpp>
#include <Geode/modify/CCKeyboardDispatcher.hpp>
#include <Geode/modify/MenuLayer.hpp>

#include "WindowAction.h"
#include "../Settings.hpp"
#include "../FsCompat.hpp"

#include <fstream>
#include <sstream>

#include <imgui-cocos.hpp>
#include "ConstData.h"

#include "Common.h"
#include "Hacks/SafeMode.h"

#include "Blur.h"

using namespace geode::prelude;

class $modify(CCKeyboardDispatcher)
{
	bool dispatchKeyboardMSG(enumKeyCodes key, bool down, bool arr, double time)
	{
		if (!arr)
		{
			int menuKey = Settings::get<int>("menu/togglekey", ImGuiKey_Tab);

			if (menuKey == VK_TAB)
				menuKey = ImGuiKey_Tab;

			if (down && (ConvertKeyEnum(key) == menuKey))
			{
				GUI::toggle();
				return true;
			}

			if (down)
			{
				for (GUI::Shortcut& s : GUI::shortcuts)
				{
					if (ConvertKeyEnum(key) == s.key)
					{
						GUI::currentShortcut = s.name;
						GUI::shortcutLoop = true;
						GUI::draw();
						GUI::shortcutLoop = false;

						Common::updateCheating();
						SafeMode::updateAuto();
					}
				}
			}

			if (!ImGuiCocos::get().isInitialized())
				return CCKeyboardDispatcher::dispatchKeyboardMSG(key, down, arr, time);

			if (const auto imKey = ConvertKeyEnum(key); imKey != ImGuiKey_None)
				ImGui::GetIO().AddKeyEvent(imKey, down);
		}

		return CCKeyboardDispatcher::dispatchKeyboardMSG(key, down, arr, time);
	}
};

class $modify(MenuLayer)
{
	bool init()
	{
		if (!GUI::hasLateInit)
		{
			GUI::lateInit();
			GUI::canToggle = true;
		}
		GUI::hasLateInit = true;

		return MenuLayer::init();
	}
};

ImVec2 GUI::getJsonPosition(const std::string& name)
{
	if (!windowPositions.contains(name))
	{
		windowPositions[name]["x"] = .0f;
		windowPositions[name]["y"] = .0f;
	}

	auto winSize = CCDirector::sharedDirector()->getOpenGLView()->getViewPortRect();

	if (windowPositions[name]["x"] > 1 || windowPositions[name]["y"] > 1)
		winSize.size = cocos2d::CCSize(1.f, 1.f);

	return {windowPositions[name]["x"].get<float>() * winSize.size.width, windowPositions[name]["y"].get<float>() * winSize.size.height};
}

void GUI::setJsonPosition(const std::string& name, ImVec2 pos)
{
	windowPositions[name]["x"] = pos.x;
	windowPositions[name]["y"] = pos.y;
}

ImVec2 GUI::getJsonSize(const std::string& name, ImVec2 defaultSize)
{
	if (!windowPositions.contains(name) || !windowPositions[name].contains("w"))
	{
		windowPositions[name]["w"] = defaultSize.x;
		windowPositions[name]["h"] = defaultSize.y;
	}

	auto winSize = CCDirector::sharedDirector()->getOpenGLView()->getViewPortRect();

	if (windowPositions[name]["w"] > 1 || windowPositions[name]["h"] > 1)
		winSize.size = cocos2d::CCSize(1.f, 1.f);

	return {windowPositions[name]["w"].get<float>() * winSize.size.width, windowPositions[name]["h"].get<float>() * winSize.size.height};
}

void GUI::setJsonSize(const std::string& name, ImVec2 size)
{
	windowPositions[name]["w"] = size.x;
	windowPositions[name]["h"] = size.y;
}

void GUI::init()
{
	hasLateInit = false;
	uiSizeFactor = CCDirector::sharedDirector()->getOpenGLView()->getFrameSize().width / 1920.0f;
	Blur::compiled = false;
	
	windowPositions = json::object();

	std::filesystem::path saveDir = toFs(Mod::get()->getSaveDir());
	std::filesystem::path resDir = toFs(Mod::get()->getResourcesDir());

	std::filesystem::path defaultStylePath = saveDir / "styles" / "default.style";
	std::filesystem::copy(resDir / "Style.style", defaultStylePath, std::filesystem::copy_options::overwrite_existing);

	std::filesystem::path defaultFontPath = saveDir / "fonts" / "Roboto-Regular.ttf";
	std::filesystem::copy(resDir / "Roboto-Regular.ttf", defaultFontPath, std::filesystem::copy_options::overwrite_existing);

	styleCombo = DirectoryCombo("Style", saveDir / "styles", "menu/style_path");
	fontCombo = DirectoryCombo("Font", saveDir / "fonts", "menu/font_path");

	std::string fontPath = Settings::get<std::string>("menu/font_path", string::wideToUtf8(defaultFontPath.wstring()));
	
	if(fontPath.empty() || !std::filesystem::exists(fontPath))
		fontPath = string::wideToUtf8(defaultFontPath.wstring());

	std::string stylePath = Settings::get<std::string>("menu/style_path", string::wideToUtf8(defaultStylePath.wstring()));
	if(stylePath.empty() || !std::filesystem::exists(stylePath))
		stylePath = string::wideToUtf8(defaultStylePath.wstring());
	
	GUI::loadStyle(stylePath);
	setFont(fontPath);

	shortcuts.clear();
	shadowTexture = cocos2d::CCTextureCache::get()->addImage(string::wideToUtf8((resDir / "shadow.png").wstring()).c_str(), true);
	load();
}

void GUI::setLateInit(const std::function<void()>& func)
{
	lateInit = func;
}

void GUI::draw()
{
	uiSizeFactor = CCDirector::sharedDirector()->getOpenGLView()->getFrameSize().width / 1920.0f;
	uiSizeFactor *= Settings::get<float>("menu/ui_scale", 1.f);

	if (!isVisible && !shortcutLoop)
		return;

	ImGui::GetStyle() = loadedStyle;

	ImGui::GetStyle().ScaleAllSizes(uiSizeFactor);

	for (WindowAction* ac : windowActions)
		ac->step(ImGui::GetIO().DeltaTime);

	for (Window& w : windows)
	{
		if(w.enabled)
			w.draw();
	}

	float transitionDuration = Settings::get<float>("menu/transition_duration", 0.35f);

	hideTimer += ImGui::GetIO().DeltaTime;
	if (hideTimer > transitionDuration)
		isVisible = false;
}

void GUI::toggle()
{
	if (!canToggle)
		return;

	Common::updateCheating();
	SafeMode::updateAuto();
	Blur::compileBlurShader();

	isVisible = true;
	toggled = !toggled;
																											//isPaused
	cocos2d::CCEGLView::sharedOpenGLView()->showCursor(toggled || !PlayLayer::get() || (PlayLayer::get() && MBO(bool, PlayLayer::get(), 0x2F17)) || (PlayLayer::get() && PlayLayer::get()->getChildByID("EndLevelLayer")));

	// 🔥🔥🔥🔥
	hideTimer = toggled ? -FLT_MAX : 0;

	if (!toggled)
		save();

	for (WindowAction* ac : windowActions)
		delete ac;

	windowActions.clear();

	int direction = std::rand() % 8 + 1;

	for (Window& w : windows)
	{
		uint8_t animationType = (w.name.length() + direction) % 8;

		ImVec2 dir;

		switch (animationType)
		{
		case 0:
			dir = {1400, 1400};
			break;
		case 1:
			dir = {1400, -1400};
			break;
		case 2:
			dir = {-1400, 1400};
			break;
		case 3:
			dir = {-1400, -1400};
			break;
		case 4:
			dir = {-2400, 0};
			break;
		case 5:
			dir = {2400, 0};
			break;
		case 6:
			dir = {0, -2400};
			break;
		case 7:
			dir = {0, 2400};
			break;
		}

		float transitionDuration = Settings::get<float>("menu/transition_duration", 0.35f);

		WindowAction* action = WindowAction::create(
			transitionDuration, &w, toggled ? w.position : ImVec2(w.position.x + dir.x, w.position.y + dir.y));
		windowActions.push_back(action);
	}
}

void GUI::addWindow(Window window)
{
	if (windowPositions.contains(window.name))
	{
		window.position = getJsonPosition(window.name);
		window.size = getJsonSize(window.name, window.size);
	}

	int direction = std::rand() % 4 + 1;

	uint8_t animationType = (window.name.length() + direction) % 4;

	switch (animationType)
	{
	case 0:
		window.renderPosition = {1400, 1400};
		break;
	case 1:
		window.renderPosition = {1400, -1400};
		break;
	case 2:
		window.renderPosition = {-1400, 1400};
		break;
	case 3:
		window.renderPosition = {-1400, -1400};
		break;
	}

	windows.push_back(window);
	windowReferences[window.name] = &windows.back();
}

void GUI::save()
{
	for (Window& w : windows)
	{
		windowPositions[w.name]["x"] = (float)w.position.x / (float)ImGui::GetIO().DisplaySize.x;
		windowPositions[w.name]["y"] = (float)w.position.y / (float)ImGui::GetIO().DisplaySize.y;
		windowPositions[w.name]["w"] = (float)w.size.x / (float)ImGui::GetIO().DisplaySize.x;
		windowPositions[w.name]["h"] = (float)w.size.y / (float)ImGui::GetIO().DisplaySize.y;
	}

	std::filesystem::path saveDir = toFs(Mod::get()->getSaveDir());

	std::ofstream f(saveDir / "windows.json");
	f << windowPositions.dump(4);
	f.close();

	f.open(saveDir / "shortcuts.json");
	json shortcutArray = json::array();

	for (Shortcut& s : shortcuts)
	{
		json shortcutObject = json::object();
		shortcutObject["name"] = s.name;
		shortcutObject["key"] = s.key;
		shortcutArray.push_back(shortcutObject);
	}

	f << shortcutArray.dump(4);
	f.close();

	(void)Mod::get()->saveData();
}

void GUI::load()
{
	std::filesystem::path saveDir = toFs(Mod::get()->getSaveDir());
	std::filesystem::path resDir = toFs(Mod::get()->getResourcesDir());

	std::ifstream f(saveDir / "windows.json");

	if (!f)
	{
		f.close();

		f.open(resDir / "default_windows.json");
	}

	if (f)
	{
		std::stringstream buffer;
		buffer << f.rdbuf();
		try
		{
			windowPositions = json::parse(buffer.str());
		}
		catch(json::parse_error& ex)
		{
			log::error("{}", ex.what());
			windowPositions = json::object();
		}
		buffer.clear();
	}
	f.close();

	f.open(saveDir / "shortcuts.json");
	if (f)
	{
		std::stringstream buffer;
		buffer << f.rdbuf();
		json shortcutArray = json::object();
		try
		{
			shortcutArray = json::parse(buffer.str());
		}
		catch(json::parse_error& ex)
		{
			log::error("{}", ex.what());
			shortcutArray = json::object();
		}
		buffer.clear();

		for (json shortcutObject : shortcutArray)
		{
			Shortcut s(shortcutObject["key"], shortcutObject["name"]);
			GUI::shortcuts.push_back(s);
		}
	}
	f.close();
}

void GUI::resetDefault()
{
	std::ifstream f(toFs(Mod::get()->getResourcesDir()) / "default_windows.json");

	if (f)
	{
		std::stringstream buffer;
		buffer << f.rdbuf();
		try
		{
			windowPositions = json::parse(buffer.str());
		}
		catch(json::parse_error& ex)
		{
			log::error("{}", ex.what());
			windowPositions = json::object();
		}
		buffer.clear();
	}
	f.close();

	for(Window& window : windows)
	{
		window.position = getJsonPosition(window.name);
		window.renderPosition = window.position;
		window.size = getJsonSize(window.name, window.size);
	}
}

void GUI::saveStyle(const ghc::filesystem::path& name)
{
	std::ofstream styleFile(name, std::ios::binary);
	if (styleFile)
	{
		styleFile.write((const char*)&loadedStyle, sizeof(ImGuiStyle));
		styleFile.write((const char*)&fontScale, sizeof(float));
	}
	styleFile.close();
}

// Estilo original de GD Mega Overlay (valores extraidos de res/Style.style).
// El archivo .style es un volcado binario de ImGuiStyle: solo vale con la misma version de
// ImGui y la misma arquitectura. Con ImGui 1.89.9 en 64 bits el tamano cambio, y cargarlo a
// ciegas dejaba los colores corruptos (ventanas azules). Por eso se aplica por campos.
static void applyBuiltinStyle()
{
	ImGuiStyle& s = GUI::loadedStyle;
	s = ImGuiStyle();
	s.Alpha = 1.0f;
	s.DisabledAlpha = 0.5f;
	s.WindowPadding = ImVec2(15.0f, 15.0f);
	s.WindowRounding = 0.0f;
	s.WindowBorderSize = 0.0f;
	s.WindowMinSize = ImVec2(32.0f, 32.0f);
	s.WindowTitleAlign = ImVec2(0.5f, 0.5f);
	s.WindowMenuButtonPosition = ImGuiDir_Left;
	s.ChildRounding = 0.0f;
	s.ChildBorderSize = 1.0f;
	s.PopupRounding = 0.0f;
	s.PopupBorderSize = 1.0f;
	s.FramePadding = ImVec2(5.0f, 4.0f);
	s.FrameRounding = 0.0f;
	s.FrameBorderSize = 0.0f;
	s.ItemSpacing = ImVec2(12.0f, 7.0f);
	s.ItemInnerSpacing = ImVec2(8.0f, 6.0f);
	s.CellPadding = ImVec2(4.0f, 2.0f);
	s.TouchExtraPadding = ImVec2(0.0f, 0.0f);
	s.IndentSpacing = 25.0f;
	s.ColumnsMinSpacing = 6.0f;
	s.ScrollbarSize = 10.0f;
	s.ScrollbarRounding = 9.0f;
	s.GrabMinSize = 5.0f;
	s.GrabRounding = 0.0f;
	s.LogSliderDeadzone = 4.0f;
	s.TabRounding = 4.0f;
	s.TabBorderSize = 0.0f;
	s.TabMinWidthForCloseButton = 0.0f;
	s.ColorButtonPosition = ImGuiDir_Right;
	s.ButtonTextAlign = ImVec2(0.5f, 0.5f);
	s.SelectableTextAlign = ImVec2(0.0f, 0.0f);
	s.DisplayWindowPadding = ImVec2(19.0f, 19.0f);
	s.DisplaySafeAreaPadding = ImVec2(3.0f, 3.0f);
	s.MouseCursorScale = 1.0f;
	s.AntiAliasedLines = true;
	s.AntiAliasedLinesUseTex = true;
	s.AntiAliasedFill = true;
	s.CurveTessellationTol = 1.25f;
	s.CircleTessellationMaxError = 1.60000002f;
	s.Colors[ImGuiCol_Text] = ImVec4(0.800000012f, 0.800000012f, 0.829999983f, 1.0f);
	s.Colors[ImGuiCol_TextDisabled] = ImVec4(1.0f, 0.0299999993f, 0.0299999993f, 1.0f);
	s.Colors[ImGuiCol_WindowBg] = ImVec4(0.0941703916f, 0.0941694453f, 0.0941694453f, 1.0f);
	s.Colors[ImGuiCol_ChildBg] = ImVec4(0.0700000003f, 0.0700000003f, 0.0900000036f, 1.0f);
	s.Colors[ImGuiCol_PopupBg] = ImVec4(0.0599999987f, 0.0500000007f, 0.0700000003f, 1.0f);
	s.Colors[ImGuiCol_Border] = ImVec4(0.430000007f, 0.430000007f, 0.5f, 0.5f);
	s.Colors[ImGuiCol_BorderShadow] = ImVec4(0.920000017f, 0.910000026f, 0.879999995f, 0.0f);
	s.Colors[ImGuiCol_FrameBg] = ImVec4(0.140000001f, 0.150000006f, 0.180000007f, 0.300000012f);
	s.Colors[ImGuiCol_FrameBgHovered] = ImVec4(0.140000001f, 0.150000006f, 0.180000007f, 0.400000006f);
	s.Colors[ImGuiCol_FrameBgActive] = ImVec4(0.140000001f, 0.150000006f, 0.180000007f, 0.5f);
	s.Colors[ImGuiCol_TitleBg] = ImVec4(0.685530901f, 0.171672463f, 0.717647076f, 1.0f);
	s.Colors[ImGuiCol_TitleBgActive] = ImVec4(0.685530901f, 0.171672463f, 0.717647076f, 1.0f);
	s.Colors[ImGuiCol_TitleBgCollapsed] = ImVec4(0.685530901f, 0.171672463f, 0.717647076f, 1.0f);
	s.Colors[ImGuiCol_MenuBarBg] = ImVec4(0.100000001f, 0.0900000036f, 0.119999997f, 1.0f);
	s.Colors[ImGuiCol_ScrollbarBg] = ImVec4(0.100000001f, 0.0900000036f, 0.119999997f, 1.0f);
	s.Colors[ImGuiCol_ScrollbarGrab] = ImVec4(0.800000012f, 0.800000012f, 0.829999983f, 0.310000002f);
	s.Colors[ImGuiCol_ScrollbarGrabHovered] = ImVec4(0.560000002f, 0.560000002f, 0.579999983f, 1.0f);
	s.Colors[ImGuiCol_ScrollbarGrabActive] = ImVec4(0.0599999987f, 0.0500000007f, 0.0700000003f, 1.0f);
	s.Colors[ImGuiCol_CheckMark] = ImVec4(0.0f, 0.800000012f, 0.0f, 0.611764729f);
	s.Colors[ImGuiCol_SliderGrab] = ImVec4(0.800000012f, 0.800000012f, 0.829999983f, 0.310000002f);
	s.Colors[ImGuiCol_SliderGrabActive] = ImVec4(0.0599999987f, 0.0500000007f, 0.0700000003f, 1.0f);
	s.Colors[ImGuiCol_Button] = ImVec4(0.250237495f, 0.236481726f, 0.269058287f, 0.300000012f);
	s.Colors[ImGuiCol_ButtonHovered] = ImVec4(0.239999995f, 0.230000004f, 0.289999992f, 1.0f);
	s.Colors[ImGuiCol_ButtonActive] = ImVec4(0.560000002f, 0.560000002f, 0.579999983f, 1.0f);
	s.Colors[ImGuiCol_Header] = ImVec4(0.25999999f, 0.589999974f, 0.980000019f, 0.310000002f);
	s.Colors[ImGuiCol_HeaderHovered] = ImVec4(0.560000002f, 0.560000002f, 0.579999983f, 1.0f);
	s.Colors[ImGuiCol_HeaderActive] = ImVec4(0.0599999987f, 0.0500000007f, 0.0700000003f, 1.0f);
	s.Colors[ImGuiCol_Separator] = ImVec4(0.430000007f, 0.430000007f, 0.5f, 0.5f);
	s.Colors[ImGuiCol_SeparatorHovered] = ImVec4(0.100000001f, 0.400000006f, 0.75f, 0.779999971f);
	s.Colors[ImGuiCol_SeparatorActive] = ImVec4(0.100000001f, 0.400000006f, 0.75f, 1.0f);
	s.Colors[ImGuiCol_ResizeGrip] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
	s.Colors[ImGuiCol_ResizeGripHovered] = ImVec4(0.560000002f, 0.560000002f, 0.579999983f, 1.0f);
	s.Colors[ImGuiCol_ResizeGripActive] = ImVec4(0.0599999987f, 0.0500000007f, 0.0700000003f, 1.0f);
	s.Colors[ImGuiCol_Tab] = ImVec4(0.595000029f, 0.0850000009f, 0.0850000009f, 1.0f);
	s.Colors[ImGuiCol_TabHovered] = ImVec4(0.48999998f, 0.0700000003f, 0.0700000003f, 1.0f);
	s.Colors[ImGuiCol_TabActive] = ImVec4(0.595000029f, 0.0850000009f, 0.0850000009f, 1.0f);
	s.Colors[ImGuiCol_TabUnfocused] = ImVec4(0.420000017f, 0.0600000024f, 0.0600000024f, 1.0f);
	s.Colors[ImGuiCol_TabUnfocusedActive] = ImVec4(0.420000017f, 0.0600000024f, 0.0600000024f, 1.0f);
	s.Colors[ImGuiCol_PlotLines] = ImVec4(0.400000006f, 0.389999986f, 0.379999995f, 0.629999995f);
	s.Colors[ImGuiCol_PlotLinesHovered] = ImVec4(0.25f, 1.0f, 0.0f, 1.0f);
	s.Colors[ImGuiCol_PlotHistogram] = ImVec4(0.400000006f, 0.389999986f, 0.379999995f, 0.629999995f);
	s.Colors[ImGuiCol_PlotHistogramHovered] = ImVec4(0.25f, 1.0f, 0.0f, 1.0f);
	s.Colors[ImGuiCol_TableHeaderBg] = ImVec4(0.189999998f, 0.189999998f, 0.200000003f, 1.0f);
	s.Colors[ImGuiCol_TableBorderStrong] = ImVec4(0.310000002f, 0.310000002f, 0.349999994f, 1.0f);
	s.Colors[ImGuiCol_TableBorderLight] = ImVec4(0.230000004f, 0.230000004f, 0.25f, 1.0f);
	s.Colors[ImGuiCol_TableRowBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
	s.Colors[ImGuiCol_TableRowBgAlt] = ImVec4(1.0f, 1.0f, 1.0f, 0.0599999987f);
	s.Colors[ImGuiCol_TextSelectedBg] = ImVec4(0.25f, 1.0f, 0.0f, 0.430000007f);
	s.Colors[ImGuiCol_DragDropTarget] = ImVec4(1.0f, 1.0f, 0.0f, 0.899999976f);
	s.Colors[ImGuiCol_NavHighlight] = ImVec4(0.25999999f, 0.589999974f, 0.980000019f, 1.0f);
	s.Colors[ImGuiCol_NavWindowingHighlight] = ImVec4(1.0f, 1.0f, 1.0f, 0.699999988f);
	s.Colors[ImGuiCol_NavWindowingDimBg] = ImVec4(0.800000012f, 0.800000012f, 0.800000012f, 0.200000003f);
	s.Colors[ImGuiCol_ModalWindowDimBg] = ImVec4(0.100000001f, 0.100000001f, 0.100000001f, 0.730000019f);
	GUI::fontScale = 16.f;
}

void GUI::loadStyle(const ghc::filesystem::path& name)
{
	std::ifstream styleFile(name, std::ios::binary);

	if (!styleFile)
	{
		applyBuiltinStyle();
		return;
	}

	styleFile.seekg(0, std::ios::end);
	size_t size = static_cast<size_t>(styleFile.tellg());
	styleFile.seekg(0, std::ios::beg);

	// Solo se acepta si fue guardado con esta misma estructura (mismo tamano exacto).
	if (size == sizeof(ImGuiStyle) || size == sizeof(ImGuiStyle) + sizeof(float))
	{
		styleFile.read((char*)&loadedStyle, sizeof(ImGuiStyle));

		if (size > sizeof(ImGuiStyle))
			styleFile.read((char*)&fontScale, sizeof(float));
		else
			fontScale = 16.f;
	}
	else
	{
		log::warn("Style: {} tiene un formato distinto ({} bytes, se esperaban {}); se usa el estilo por defecto", name.string(), size, sizeof(ImGuiStyle) + sizeof(float));
		applyBuiltinStyle();
	}

	styleFile.close();
}

void GUI::setFont(const ghc::filesystem::path& font)
{
	ImFont* fnt = ImGui::GetIO().Fonts->AddFontFromFileTTF(string::wideToUtf8(font.wstring()).c_str(), fontScale * uiSizeFactor);
	ImGui::GetIO().FontDefault = fnt;
	
}

void GUI::setStyle()
{
	float r = Settings::get<float>("menu/window/color/r", 1.f);
	float g = Settings::get<float>("menu/window/color/g", 0.f);
	float b = Settings::get<float>("menu/window/color/b", 0.f);

	if (Settings::get<bool>("menu/window/rainbow/enabled"))
	{
		ImGui::ColorConvertHSVtoRGB(
			ImGui::GetTime() * Settings::get<float>("menu/window/rainbow/speed", .4f),
			Settings::get<float>("menu/window/rainbow/brightness", .8f),
			Settings::get<float>("menu/window/rainbow/brightness"),
			r, g, b
		);

		GUI::loadedStyle.Colors[ImGuiCol_Border] = { r, g, b, 1 };
		GUI::loadedStyle.Colors[ImGuiCol_TitleBg] = { r, g, b, 1 };
		GUI::loadedStyle.Colors[ImGuiCol_TitleBgCollapsed] = { r, g, b, 1 };
		GUI::loadedStyle.Colors[ImGuiCol_TitleBgActive] = { r, g, b, 1 };

		GUI::loadedStyle.Colors[ImGuiCol_Tab] = { r * .85f, g * .85f, b * .85f, 1 };
		GUI::loadedStyle.Colors[ImGuiCol_TabActive] = { r * .85f, g * .85f, b * .85f, 1 };
		GUI::loadedStyle.Colors[ImGuiCol_TabHovered] = { r * .70f, g * .70f, b * .70f, 1 };
		GUI::loadedStyle.Colors[ImGuiCol_TabUnfocused] = { r * .60f, g * .60f, b * .60f, 1 };
		GUI::loadedStyle.Colors[ImGuiCol_TabUnfocusedActive] = { r * .60f, g * .60f, b * .60f, 1 };
	}
	else
	{
		GUI::loadedStyle.Colors[ImGuiCol_TitleBg] = { r, g, b, 1.f };
		GUI::loadedStyle.Colors[ImGuiCol_TitleBgActive] = { r, g, b, 1.f };
		GUI::loadedStyle.Colors[ImGuiCol_TitleBgCollapsed] = { r, g, b, 1.f };
	}
}

bool GUI::shouldRender()
{
		return isVisible && !shortcutLoop;
}
