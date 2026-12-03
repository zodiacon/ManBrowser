#pragma once

#include <Settings.h>

// kept under HKCU\SOFTWARE\ScorpioSoftware\ManBrowser
class AppSettings : public Settings {
public:
	BEGIN_SETTINGS(AppSettings)
		SETTING(DarkMode, 0, SettingType::Bool);
		SETTING(ViewToolBar, 1, SettingType::Bool);
		SETTING(ViewStatusBar, 1, SettingType::Bool);
		SETTING(IndexWidth, 300, SettingType::Int32);	// the index pane, in DIPs
		SETTING(Zoom, 100, SettingType::Int32);
		SETTING_STRING(FontName, L"");				// the pages' text; empty: the view's (Segoe UI)
		SETTING(FontSize, 0, SettingType::Int32);	// in tenths of a point; 0: the view's (12 points)
		SETTING_STRING(CodeFontName, L"");			// the code's (monospace); empty: the view's (Cascadia Mono, Consolas)
		SETTING_STRING(DatabasePath, L"");			// empty: mandb.sqlite next to the executable
		SETTING_STRING(OpenTabs, L"");			// the pages of the tabs: a line each, name<tab>section
		SETTING(ActiveTab, 0, SettingType::Int32);
		SETTING_STRING(Favorites, L"");				// a line each: name<tab>section<tab>summary
		SETTING_STRING(RecentPages, L"");			// the same, the latest first
		SETTING_STRING(SearchText, L"");				// the last search
		SETTING(SearchFlags, 3, SettingType::Int32);	// its SearchFlags (whole words, ignoring case)
		SETTING_STRING(IndexFilter, L"");			// the index's filter
		SETTING_STRING(IndexExpanded, L"");			// its open sections: their chapters ("23")
		SETTING(ExportFormat, 1, SettingType::Int32);	// File > Export Page's last: 1 Markdown, 2 HTML, 3 plain text
	END_SETTINGS

	DEF_SETTING(DarkMode, bool)
	DEF_SETTING(ViewToolBar, bool)
	DEF_SETTING(ViewStatusBar, bool)
	DEF_SETTING(IndexWidth, int)
	DEF_SETTING(Zoom, int)
	DEF_SETTING_STRING(FontName)
	DEF_SETTING(FontSize, int)
	DEF_SETTING_STRING(CodeFontName)
	DEF_SETTING_STRING(DatabasePath)
	DEF_SETTING_STRING(OpenTabs)
	DEF_SETTING(ActiveTab, int)
	DEF_SETTING_STRING(Favorites)
	DEF_SETTING_STRING(RecentPages)
	DEF_SETTING_STRING(SearchText)
	DEF_SETTING(SearchFlags, int)
	DEF_SETTING_STRING(IndexFilter)
	DEF_SETTING_STRING(IndexExpanded)
	DEF_SETTING(ExportFormat, int)
};
