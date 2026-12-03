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
	DECLARE_FRAME_WND_CLASS(nullptr, IDR_MAINFRAME)

	enum : UINT { WM_RESTORE_TABS = WM_APP + 1 };

	CMainFrame() : m_Index(*this) {}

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
		NOTIFY_CODE_HANDLER(TBVN_PAGEACTIVATED, OnTabActivated)
		NOTIFY_CODE_HANDLER(TBVN_TABCLOSEBTN, OnTabCloseButton)
		NOTIFY_CODE_HANDLER(TBVN_CONTEXTMENU, OnTabContextMenu)
		COMMAND_ID_HANDLER(ID_APP_EXIT, OnFileExit)
		COMMAND_ID_HANDLER(ID_FILE_OPENDATABASE, OnOpenDatabase)
		COMMAND_ID_HANDLER(ID_FILE_NEWTAB, OnNewTab)
		COMMAND_ID_HANDLER(ID_FILE_CLOSETAB, OnCloseTab)
		COMMAND_ID_HANDLER(ID_EDIT_COPY, OnEditCopy)
		COMMAND_ID_HANDLER(ID_EDIT_SELECT_ALL, OnEditSelectAll)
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
		COMMAND_ID_HANDLER(ID_GO_BACK, OnGoBack)
		COMMAND_ID_HANDLER(ID_GO_FORWARD, OnGoForward)
		COMMAND_ID_HANDLER(ID_GO_INDEX, OnGoIndex)
		COMMAND_ID_HANDLER(ID_APP_ABOUT, OnAppAbout)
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
	LRESULT OnTabActivated(int, LPNMHDR, BOOL&);
	LRESULT OnTabCloseButton(int, LPNMHDR, BOOL&);
	LRESULT OnTabContextMenu(int, LPNMHDR, BOOL&);
	LRESULT OnFileExit(WORD, WORD, HWND, BOOL&);
	LRESULT OnOpenDatabase(WORD, WORD, HWND, BOOL&);
	LRESULT OnNewTab(WORD, WORD, HWND, BOOL&);
	LRESULT OnCloseTab(WORD, WORD, HWND, BOOL&);
	LRESULT OnEditCopy(WORD, WORD, HWND, BOOL&);
	LRESULT OnEditSelectAll(WORD, WORD, HWND, BOOL&);
	LRESULT OnEditFind(WORD, WORD, HWND, BOOL&);
	LRESULT OnEditFindNext(WORD, WORD id, HWND, BOOL&);
	LRESULT OnEditSearch(WORD, WORD, HWND, BOOL&);
	LRESULT OnGoSection(WORD, WORD, HWND, BOOL&);
	LRESULT OnZoom(WORD, WORD id, HWND, BOOL&);
	LRESULT OnViewToolBar(WORD, WORD, HWND, BOOL&);
	LRESULT OnViewStatusBar(WORD, WORD, HWND, BOOL&);
	LRESULT OnOptionsDarkMode(WORD, WORD, HWND, BOOL&);
	LRESULT OnOptionsFont(WORD, WORD, HWND, BOOL&);
	LRESULT OnGoBack(WORD, WORD, HWND, BOOL&);
	LRESULT OnGoForward(WORD, WORD, HWND, BOOL&);
	LRESULT OnGoIndex(WORD, WORD, HWND, BOOL&);
	LRESULT OnAppAbout(WORD, WORD, HWND, BOOL&);

	bool OpenDatabase(PCWSTR path, bool quiet);
	void OpenStartupDatabase();
	void SaveTabs();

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
	static void ApplyTextFont(CMarkdownViewCtrl& view);	// the font chosen in Options > Font
	void InitMenu(UINT dpi);
	void CreateToolBar();
	void UpdateToolBar();
	void UpdateToolBarBand();
	bool FocusIsEdit() const;
	static std::wstring ExeFolder();

	ManDatabase m_Db;
	CCustomSplitterWindow m_Splitter;
	CIndexPane m_Index;
	CNativeCustomTabView m_Tabs;
	CToolBarCtrl m_ToolBar;
	CFont m_Font;
	UINT m_Dpi{ 96 };
	int m_Zoom{ 100 };      // all the tabs'
};
