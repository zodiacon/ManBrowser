#pragma once

#include <CustomSplitterWindow.h>
#include <NativeCustomTabView.h>
#include "resource.h"
#include "ManDatabase.h"
#include "IndexPane.h"
#include "PagePane.h"

class CMainFrame :
	public CFrameWindowImpl<CMainFrame>,
	public CUpdateUI<CMainFrame>,
	public CMessageFilter,
	public CIdleHandler,
	public IIndexHost,
	public IPageHost {
public:
	// (found by a second ManBrowser run with pages to open: it gives them to this one)
	DECLARE_FRAME_WND_CLASS(L"ManBrowserFrame", IDR_MAINFRAME)

	enum : UINT { WM_RESTORE_TABS = WM_APP + 1, WM_OPEN_ARGS };
	static constexpr ULONG_PTR CopyDataArgs = 'MANB';     // WM_COPYDATA: the command line's arguments, a line each

	// the pages of the command line (ManBrowser [section] name..., name(section)), opened at the start
	explicit CMainFrame(std::vector<std::wstring> args = {}) : m_Index(*this), m_Args(std::move(args)) {}
	static std::wstring Usage();

	BOOL PreTranslateMessage(MSG* pMsg) override;
	BOOL OnIdle() override;

	BEGIN_UPDATE_UI_MAP(CMainFrame)
		UPDATE_ELEMENT(ID_GO_BACK, UPDUI_MENUPOPUP | UPDUI_TOOLBAR)
		UPDATE_ELEMENT(ID_GO_FORWARD, UPDUI_MENUPOPUP | UPDUI_TOOLBAR)
		UPDATE_ELEMENT(ID_VIEW_TOOLBAR, UPDUI_MENUPOPUP)
		UPDATE_ELEMENT(ID_VIEW_STATUS_BAR, UPDUI_MENUPOPUP)
		UPDATE_ELEMENT(ID_OPTIONS_DARKMODE, UPDUI_MENUPOPUP)
	END_UPDATE_UI_MAP()

	BEGIN_MSG_MAP(CMainFrame)
		MESSAGE_HANDLER(WM_CREATE, OnCreate)
		MESSAGE_HANDLER(WM_DESTROY, OnDestroy)
		MESSAGE_HANDLER(WM_DPICHANGED, OnDpiChanged)
		MESSAGE_HANDLER(WM_RESTORE_TABS, OnRestoreTabs)
		MESSAGE_HANDLER(WM_OPEN_ARGS, OnOpenArgs)
		MESSAGE_HANDLER(WM_COPYDATA, OnCopyData)
		MESSAGE_HANDLER(WM_INITMENUPOPUP, OnInitMenuPopup)
		NOTIFY_CODE_HANDLER(TBVN_PAGEACTIVATED, OnTabActivated)
		NOTIFY_CODE_HANDLER(TBVN_TABCLOSEBTN, OnTabCloseButton)
		NOTIFY_CODE_HANDLER(TBVN_CONTEXTMENU, OnTabContextMenu)
		COMMAND_ID_HANDLER(ID_APP_EXIT, OnFileExit)
		COMMAND_ID_HANDLER(ID_FILE_OPENDATABASE, OnOpenDatabase)
		COMMAND_ID_HANDLER(ID_FILE_NEWTAB, OnNewTab)
		COMMAND_ID_HANDLER(ID_FILE_CLOSETAB, OnCloseTab)
		COMMAND_ID_HANDLER(ID_FILE_EXPORTPAGE, OnFileExport)
		COMMAND_ID_HANDLER(ID_FILE_PRINTPAGE, OnFilePrint)
		COMMAND_ID_HANDLER(ID_EDIT_COPY, OnEditCopy)
		COMMAND_ID_HANDLER(ID_EDIT_SELECT_ALL, OnEditSelectAll)
		COMMAND_ID_HANDLER(ID_EDIT_COPYNAME, OnEditCopyName)
		COMMAND_ID_HANDLER(ID_EDIT_FIND, OnEditFind)
		COMMAND_ID_HANDLER(ID_EDIT_FINDNEXT, OnEditFindNext)
		COMMAND_ID_HANDLER(ID_EDIT_FINDPREV, OnEditFindNext)
		COMMAND_ID_HANDLER(ID_EDIT_SEARCH, OnEditSearch)
		COMMAND_ID_HANDLER(ID_GO_SECTION, OnGoSection)
		COMMAND_ID_HANDLER(ID_VIEW_ZOOMIN, OnZoom)
		COMMAND_ID_HANDLER(ID_VIEW_ZOOMOUT, OnZoom)
		COMMAND_ID_HANDLER(ID_VIEW_ZOOMRESET, OnZoom)
		COMMAND_ID_HANDLER(ID_VIEW_TOOLBAR, OnViewToolBar)
		COMMAND_ID_HANDLER(ID_VIEW_STATUS_BAR, OnViewStatusBar)
		COMMAND_ID_HANDLER(ID_OPTIONS_DARKMODE, OnOptionsDarkMode)
		COMMAND_ID_HANDLER(ID_OPTIONS_FONT, OnOptionsFont)
		COMMAND_ID_HANDLER(ID_OPTIONS_CODEFONT, OnOptionsCodeFont)
		COMMAND_ID_HANDLER(ID_OPTIONS_RESETFONTS, OnOptionsResetFonts)
		COMMAND_ID_HANDLER(ID_GO_BACK, OnGoBack)
		COMMAND_ID_HANDLER(ID_GO_FORWARD, OnGoForward)
		COMMAND_ID_HANDLER(ID_GO_INDEX, OnGoIndex)
		COMMAND_ID_HANDLER(ID_APP_ABOUT, OnAppAbout)
		COMMAND_ID_HANDLER(ID_FAVORITES_TOGGLE, OnFavoritesToggle)
		COMMAND_RANGE_HANDLER(ID_FAVORITE_FIRST, ID_FAVORITE_LAST, OnOpenSavedPage)
		COMMAND_RANGE_HANDLER(ID_RECENT_FIRST, ID_RECENT_LAST, OnOpenSavedPage)
		CHAIN_MSG_MAP(CUpdateUI<CMainFrame>)
		CHAIN_MSG_MAP(CFrameWindowImpl<CMainFrame>)
	END_MSG_MAP()

private:
	// IIndexHost
	void OnIndexSelect(ManEntry const& entry) override;
	void OnIndexOpenInNewTab(ManEntry const& entry) override;
	// IPageHost
	bool OnLinkClick(CPagePane& pane, PCWSTR url, bool newTab) override;
	void OnHotLink(PCWSTR url) override;
	// both
	UINT TrackMenu(HMENU hMenu, POINT pt) override;

	LRESULT OnCreate(UINT, WPARAM, LPARAM, BOOL&);
	LRESULT OnDestroy(UINT, WPARAM, LPARAM, BOOL&);
	LRESULT OnDpiChanged(UINT, WPARAM, LPARAM, BOOL&);
	LRESULT OnRestoreTabs(UINT, WPARAM, LPARAM, BOOL&);
	LRESULT OnOpenArgs(UINT, WPARAM, LPARAM, BOOL&);
	LRESULT OnCopyData(UINT, WPARAM, LPARAM, BOOL&);
	LRESULT OnTabActivated(int, LPNMHDR, BOOL&);
	LRESULT OnTabCloseButton(int, LPNMHDR, BOOL&);
	LRESULT OnTabContextMenu(int, LPNMHDR, BOOL&);
	LRESULT OnFileExit(WORD, WORD, HWND, BOOL&);
	LRESULT OnOpenDatabase(WORD, WORD, HWND, BOOL&);
	LRESULT OnNewTab(WORD, WORD, HWND, BOOL&);
	LRESULT OnCloseTab(WORD, WORD, HWND, BOOL&);
	LRESULT OnFileExport(WORD, WORD, HWND, BOOL&);
	LRESULT OnFilePrint(WORD, WORD, HWND, BOOL&);
	LRESULT OnEditCopy(WORD, WORD, HWND, BOOL&);
	LRESULT OnEditSelectAll(WORD, WORD, HWND, BOOL&);
	LRESULT OnEditCopyName(WORD, WORD, HWND, BOOL&);
	LRESULT OnEditFind(WORD, WORD, HWND, BOOL&);
	LRESULT OnEditFindNext(WORD, WORD id, HWND, BOOL&);
	LRESULT OnEditSearch(WORD, WORD, HWND, BOOL&);
	LRESULT OnGoSection(WORD, WORD, HWND, BOOL&);
	LRESULT OnZoom(WORD, WORD id, HWND, BOOL&);
	LRESULT OnViewToolBar(WORD, WORD, HWND, BOOL&);
	LRESULT OnViewStatusBar(WORD, WORD, HWND, BOOL&);
	LRESULT OnOptionsDarkMode(WORD, WORD, HWND, BOOL&);
	LRESULT OnOptionsFont(WORD, WORD, HWND, BOOL&);
	LRESULT OnOptionsCodeFont(WORD, WORD, HWND, BOOL&);
	LRESULT OnOptionsResetFonts(WORD, WORD, HWND, BOOL&);
	void ApplyTextFonts();      // to every tab
	LRESULT OnGoBack(WORD, WORD, HWND, BOOL&);
	LRESULT OnGoForward(WORD, WORD, HWND, BOOL&);
	LRESULT OnGoIndex(WORD, WORD, HWND, BOOL&);
	LRESULT OnAppAbout(WORD, WORD, HWND, BOOL&);
	LRESULT OnInitMenuPopup(UINT, WPARAM, LPARAM, BOOL&);
	LRESULT OnFavoritesToggle(WORD, WORD, HWND, BOOL&);
	LRESULT OnOpenSavedPage(WORD, WORD id, HWND, BOOL&);

	// a page in the favorites or the recent pages: by name and section (a database built again has other ids)
	struct SavedPage {
		std::wstring Name, Section, Summary;
		bool Is(ManPage const& page) const {
			return Name == page.Name && Section == page.Section;
		}
	};
	static std::vector<SavedPage> ParseSavedPages(std::wstring const& text);
	static std::wstring FormatSavedPages(std::vector<SavedPage> const& pages);
	void FillSavedPagesMenu(CMenuHandle menu, int keep, std::vector<SavedPage> const& pages, UINT firstId, UINT emptyId);
	void AddRecent(ManPage const& page);

	bool OpenDatabase(PCWSTR path, bool quiet);
	void OpenStartupDatabase();
	void SaveTabs();
	void OpenArgs(std::vector<std::wstring> const& args);
	bool CopyPageName(CPagePane const* pane);
	// export and print: what the tab shows, its title (fork(2)) and its file's name (fork.2)
	void PageNames(CPagePane const& pane, std::wstring& title, std::wstring& fileName) const;
	std::wstring PageHtml(CPagePane& pane, bool print) const;

	// the tabs
	CPagePane* NewTab();
	CPagePane* PaneAt(int index) const;
	CPagePane* ActivePane() const;
	int TabIndexOf(CPagePane const& pane) const;
	void CloseTab(int index);
	void ShowPage(CPagePane& pane, int pageId, bool addToHistory);
	CPagePane* OpenPage(int pageId, bool newTab);
	void ShowSearch(CPagePane& pane, std::wstring const& query, int flags, bool addToHistory);
	void ShowEntry(CPagePane& pane, CPagePane::Entry const& entry, bool addToHistory);
	void AddToHistory(CPagePane& pane);
	static std::wstring EscapeMarkdown(std::wstring_view text);
	static std::wstring SnippetToMarkdown(std::wstring_view snippet);
	void ShowWelcome(CPagePane& pane);
	void UpdateActiveTab();     // the window's title, the status bar and the index follow the active tab

	void SetStatus(PCWSTR text);
	void UpdateFonts(UINT dpi);
	void UpdateImages(UINT dpi);    // the sections' icons of the index and of the tabs, in the size of the DPI
	static void ApplyTextFont(CMarkdownViewCtrl& view);	// the fonts chosen in Options > Font and Code Font
	void InitMenu(UINT dpi);
	void CreateToolBar();
	void UpdateToolBar();
	void UpdateToolBarBand();
	bool FocusIsEdit() const;
	static std::wstring ExeFolder();

	std::vector<std::wstring> m_Args;       // of the command line, until they're opened
	ManDatabase m_Db;
	CCustomSplitterWindow m_Splitter;
	CIndexPane m_Index;
	CNativeCustomTabView m_Tabs;
	CToolBarCtrl m_ToolBar;
	CFont m_Font;
	UINT m_Dpi{ 96 };
	int m_Zoom{ 100 };      // all the tabs'
	std::vector<SavedPage> m_Favorites;     // in the order they were added
	std::vector<SavedPage> m_Recent;        // the latest first
	static constexpr int MaxRecent = ID_RECENT_LAST - ID_RECENT_FIRST + 1;
};
