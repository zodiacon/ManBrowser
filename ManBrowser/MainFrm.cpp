#include "pch.h"
#include "MainFrm.h"
#include "AppSettings.h"
#include "AboutDlg.h"
#include "SearchDlg.h"
#include "Clipboard.h"
#include "SectionIcons.h"
#include <WTLHelper.h>
#include <DpiHelper.h>
#include <ToolbarHelper.h>
#include <format>
#include <dlgs.h>
#include <regex>

namespace {
	// the toolbar's buttons and images; its icons are 24 x 24 at 96 DPI
	ToolBarButtonInfo const ToolBarButtons[] = {
		{ ID_GO_BACK, IDI_BACK },
		{ ID_GO_FORWARD, IDI_FORWARD },
		{ 0 },
		{ ID_FILE_OPENDATABASE, IDI_OPEN },
		{ 0 },
		{ ID_EDIT_COPY, IDI_COPY },
		{ ID_EDIT_SELECT_ALL, IDI_SELECTALL },
		{ 0 },
		{ ID_EDIT_FIND, IDI_FIND },
		{ ID_EDIT_FINDPREV, IDI_FINDPREV },
		{ ID_EDIT_FINDNEXT, IDI_FINDNEXT },
	};
	int const ToolBarIconSize = 24;

	// the menu items with icons (the toolbar's)
	MenuItemData const MenuIcons[] = {
		{ ID_GO_BACK, IDI_BACK },
		{ ID_GO_FORWARD, IDI_FORWARD },
		{ ID_FILE_OPENDATABASE, IDI_OPEN },
		{ ID_EDIT_COPY, IDI_COPY },
		{ ID_EDIT_SELECT_ALL, IDI_SELECTALL },
		{ ID_EDIT_FIND, IDI_FIND },
		{ ID_EDIT_FINDNEXT, IDI_FINDNEXT },
		{ ID_EDIT_FINDPREV, IDI_FINDPREV },
	};

	// Options > Code Font: the font dialog with its list of faces (monospace) and the sample, no style, size or script
	// (the code is regular, and its size follows the text's)
	class CCodeFontDialog : public CFontDialogImpl<CCodeFontDialog> {
	public:
		CCodeFontDialog(LPLOGFONT lf, HWND hWndParent) : CFontDialogImpl<CCodeFontDialog>(lf,
			CF_SCREENFONTS | CF_FIXEDPITCHONLY | CF_NOVERTFONTS | CF_NOSCRIPTSEL, nullptr, hWndParent) {}

		BEGIN_MSG_MAP(CCodeFontDialog)
			MESSAGE_HANDLER(WM_INITDIALOG, OnInitDialog)
		END_MSG_MAP()

	private:
		LRESULT OnInitDialog(UINT, WPARAM, LPARAM, BOOL& bHandled) {
			for (int id : { stc2, cmb2, stc3, cmb3, stc7, cmb5 })
				GetDlgItem(id).ShowWindow(SW_HIDE);
			SetWindowText(L"Code Font");
			bHandled = FALSE;
			return TRUE;
		}
	};
}

BOOL CMainFrame::PreTranslateMessage(MSG* pMsg) {
	// (the tab view: Ctrl+Tab, Ctrl+Shift+Tab, then the active page's keys)
	// a middle click on a tab closes it
	if (pMsg->message == WM_MBUTTONUP && pMsg->hwnd == m_Tabs.m_tab) {
		TCHITTESTINFO hti{ { GET_X_LPARAM(pMsg->lParam), GET_Y_LPARAM(pMsg->lParam) } };
		if (int index = m_Tabs.m_tab.HitTest(&hti); index >= 0) {
			CloseTab(index);
			return TRUE;
		}
	}
	if (m_Index.PreTranslateMessage(pMsg) || m_Tabs.PreTranslateMessage(pMsg))
		return TRUE;
	return CFrameWindowImpl<CMainFrame>::PreTranslateMessage(pMsg);
}

BOOL CMainFrame::OnIdle() {
	auto pane = ActivePane();
	UIEnable(ID_GO_BACK, pane && pane->HistoryPos > 0);
	UIEnable(ID_GO_FORWARD, pane && pane->HistoryPos + 1 < (int)pane->History.size());
	UIUpdateToolBar();
	return FALSE;
}

LRESULT CMainFrame::OnCreate(UINT, WPARAM, LPARAM, BOOL&) {
	auto& settings = AppSettings::Get();
	m_Dpi = DpiHelper::GetDpi(m_hWnd);
	m_Zoom = std::clamp(settings.Zoom(), 25, 400);
	m_Favorites = ParseSavedPages(settings.Favorites());
	m_Recent = ParseSavedPages(settings.RecentPages());
	if (m_Recent.size() > MaxRecent)
		m_Recent.resize(MaxRecent);

	CreateToolBar();
	CreateSimpleStatusBar();
	if (!settings.ViewStatusBar())
		::ShowWindow(m_hWndStatusBar, SW_HIDE);

	m_hWndClient = m_Splitter.Create(m_hWnd, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS);
	m_Index.Create(m_Splitter, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS);
	m_Tabs.Create(m_Splitter, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN | WS_CLIPSIBLINGS);
	m_Splitter.SetSplitterExtendedStyle(0);	// not proportional: the index keeps its width
	m_Splitter.SetSplitterPanes(m_Index, m_Tabs);
	UpdateLayout();
	m_Splitter.SetSplitterPos(DpiHelper::Scale(std::max(120, settings.IndexWidth()), m_Dpi));
	UpdateFonts(m_Dpi);
	UpdateImages(m_Dpi);

	InitMenu(m_Dpi);
	UIAddMenuBar(m_hWnd);
	UIAddToolBar(m_ToolBar);    // (Back and Forward, as the active tab's history allows)
	UISetCheck(ID_VIEW_TOOLBAR, settings.ViewToolBar());
	UISetCheck(ID_VIEW_STATUS_BAR, settings.ViewStatusBar());
	UISetCheck(ID_OPTIONS_DARKMODE, settings.DarkMode());

	auto pLoop = _Module.GetMessageLoop();
	pLoop->AddMessageFilter(this);
	pLoop->AddIdleHandler(this);

	OpenStartupDatabase();
	return 0;
}

LRESULT CMainFrame::OnDestroy(UINT, WPARAM, LPARAM, BOOL& bHandled) {
	// (the tabs are still there: children are destroyed after their parent hears of it)
	auto& settings = AppSettings::Get();
	settings.SaveWindowPosition(m_hWnd, L"MainWindow");
	settings.IndexWidth(::MulDiv(m_Splitter.GetSplitterPos(), 96, m_Dpi));
	settings.Zoom(m_Zoom);
	SaveTabs();
	settings.Favorites(FormatSavedPages(m_Favorites));
	settings.RecentPages(FormatSavedPages(m_Recent));
	std::wstring filter, expanded;
	m_Index.GetState(filter, expanded);
	settings.IndexFilter(filter);
	settings.IndexExpanded(expanded);

	auto pLoop = _Module.GetMessageLoop();
	pLoop->RemoveMessageFilter(this);
	pLoop->RemoveIdleHandler(this);
	bHandled = FALSE;
	return 0;
}

LRESULT CMainFrame::OnDpiChanged(UINT, WPARAM wParam, LPARAM lParam, BOOL&) {
	UINT dpi = HIWORD(wParam);
	int pos = m_Splitter.GetSplitterPos();
	auto rc = reinterpret_cast<RECT const*>(lParam);
	SetWindowPos(nullptr, rc, SWP_NOZORDER | SWP_NOACTIVATE);
	UpdateFonts(dpi);
	UpdateImages(dpi);
	InitMenu(dpi);
	DrawMenuBar();
	UpdateToolBar();
	m_Splitter.SetSplitterPos(::MulDiv(pos, dpi, m_Dpi));
	m_Dpi = dpi;
	return 0;
}

void CMainFrame::UpdateFonts(UINT dpi) {
	NONCLIENTMETRICS ncm{ sizeof(ncm) };
	if (!::SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0, dpi))
		return;
	CFont font;
	font.CreateFontIndirect(&ncm.lfMessageFont);
	m_Index.SetFont(font);
	m_Tabs.SetFont(font);
	for (int i = 0; i < m_Tabs.GetPageCount(); i++)
		PaneAt(i)->SetFont(font);
	m_Font.Attach(font.Detach());      // the old one goes now that nothing uses it
}

void CMainFrame::UpdateImages(UINT dpi) {
	int size = DpiHelper::SmallIconSize(dpi);
	m_Index.SetImages(SectionIcons::Create(size));
	// (the tab view destroys its image list when it's destroyed, the one before is ours)
	if (HIMAGELIST old = m_Tabs.SetImageList(SectionIcons::Create(size)))
		::ImageList_Destroy(old);
}

// the icons of the menu items, in the size of the DPI (and on the menu's background: again when the mode changes)
void CMainFrame::InitMenu(UINT dpi) {
	WTLHelper::InitMenu(GetMenu(), MenuIcons, _countof(MenuIcons), DpiHelper::SmallIconSize(dpi));
}

// a context menu (of the index, a page or a tab), with the icons of its commands; returns the command picked, not sent
UINT CMainFrame::TrackMenu(HMENU hMenu, POINT pt) {
	WTLHelper::InitMenu(hMenu, MenuIcons, _countof(MenuIcons), DpiHelper::SmallIconSize(m_Dpi));
	return ::TrackPopupMenuEx(hMenu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, m_hWnd, nullptr);
}

void CMainFrame::CreateToolBar() {
	CreateSimpleReBar(ATL_SIMPLE_REBAR_NOBORDER_STYLE);
	m_ToolBar = ToolbarHelper::CreateAndInitToolBar(m_hWnd, ToolBarButtons, _countof(ToolBarButtons), ToolBarIconSize);
	AddSimpleReBarBand(m_ToolBar);
	if (!AppSettings::Get().ViewToolBar())
		CReBarCtrl(m_hWndToolBar).ShowBand(0, FALSE);
}

// the toolbar's band as wide and as high as its buttons
void CMainFrame::UpdateToolBarBand() {
	CRect rc;
	m_ToolBar.GetItemRect(m_ToolBar.GetButtonCount() - 1, &rc);
	REBARBANDINFO band{ sizeof(band), RBBIM_CHILDSIZE };
	band.cxMinChild = rc.right;
	band.cyMinChild = rc.Height();
	CReBarCtrl rebar(m_hWndToolBar);
	rebar.SetBandInfo(rebar.IdToIndex(ATL_IDW_BAND_FIRST), &band);
	UpdateLayout();
}

// the DPI changed: the images in their new size, and the band as high as the buttons now are
void CMainFrame::UpdateToolBar() {
	ToolbarHelper::UpdateToolBarImages(m_ToolBar, ToolBarButtons, _countof(ToolBarButtons), ToolBarIconSize);
	UpdateToolBarBand();
}

//
// the database
//

std::wstring CMainFrame::ExeFolder() {
	WCHAR path[MAX_PATH];
	::GetModuleFileName(nullptr, path, _countof(path));
	std::wstring folder(path);
	return folder.substr(0, folder.rfind(L'\\') + 1);
}

void CMainFrame::OpenStartupDatabase() {
	auto& settings = AppSettings::Get();
	auto saved = settings.DatabasePath();
	bool ok = !saved.empty() && OpenDatabase(saved.c_str(), true);
	if (!ok)
		ok = OpenDatabase((ExeFolder() + L"mandb.sqlite").c_str(), true);
	if (!ok) {
		NewTab();       // how to get a database
		PostMessage(WM_OPEN_ARGS);      // (to say there's none)
		return;
	}
	// the index as it was: its filter and the sections that were open
	m_Index.SetState(settings.IndexFilter(), settings.IndexExpanded());
	// the pages that were open last time, once the window has its size (the index scrolls to the active one), then
	// those of the command line
	PostMessage(WM_RESTORE_TABS);
	PostMessage(WM_OPEN_ARGS);
}

LRESULT CMainFrame::OnOpenArgs(UINT, WPARAM, LPARAM, BOOL&) {
	auto args = std::move(m_Args);
	m_Args.clear();
	if (!args.empty())
		OpenArgs(args);
	return 0;
}

std::wstring CMainFrame::Usage() {
	return L"ManBrowser [section] name...\n"
		L"ManBrowser name(section)...\n\n"
		L"Opens the pages, each in a tab (in the window of ManBrowser if it's running).\n\n"
		L"ManBrowser fork\n"
		L"ManBrowser 2 fork wait\n"
		L"ManBrowser printf(3) man:open(2)\n\n"
		L"A name that isn't a page is searched for.";
}

// Like man's: a section applies to the names after it (2 fork wait); name(section) and man:name(section) say both.
// Each page in a tab of its own (the start page's, if that's the tab shown); a name with no page, a search.
void CMainFrame::OpenArgs(std::vector<std::wstring> const& args) {
	if (!m_Db.IsOpen()) {
		::MessageBeep(MB_ICONWARNING);
		SetStatus(L"No database is open: the pages of the command line can't be shown");
		return;
	}
	auto isSection = [](std::wstring_view s) {
		return !s.empty() && s.size() <= 8 && (iswdigit(s[0]) || s == L"n" || s == L"l") &&
			std::ranges::all_of(s, [](WCHAR c) { return iswalnum(c) != 0; });
	};
	auto target = [&]() {
		auto pane = ActivePane();
		return pane && pane->PageId == 0 && pane->Query.empty() && pane->History.empty() ? pane : NewTab();
	};
	std::wstring section;
	std::vector<std::wstring> missing;
	for (size_t i = 0; i < args.size(); i++) {
		std::wstring_view arg = args[i];
		if (arg.empty() || arg[0] == L'-' || arg[0] == L'/')
			continue;       // (an option: none yet)
		if (isSection(arg) && i + 1 < args.size()) {
			section = arg;
			continue;
		}
		if (arg.starts_with(L"man:"))
			arg.remove_prefix(4);
		std::wstring_view name = arg, sec = section;
		if (auto open = arg.rfind(L'('); open != std::wstring_view::npos && open > 0 && arg.ends_with(L')')) {
			name = arg.substr(0, open);
			sec = arg.substr(open + 1, arg.size() - open - 2);
		}
		if (int id = m_Db.Resolve(name, sec))
			ShowPage(*target(), id, true);
		else
			missing.emplace_back(name);
	}
	for (auto const& name : missing)
		ShowSearch(*target(), name, SearchDefault, true);
	if (auto pane = ActivePane())
		pane->View().SetFocus();
}

// a second ManBrowser run gives this one its command line
LRESULT CMainFrame::OnCopyData(UINT, WPARAM, LPARAM lParam, BOOL&) {
	auto cds = reinterpret_cast<COPYDATASTRUCT const*>(lParam);
	if (cds->dwData != CopyDataArgs)
		return FALSE;
	std::wstring_view text(static_cast<PCWSTR>(cds->lpData), cds->cbData / sizeof(WCHAR));
	std::vector<std::wstring> args;
	for (size_t start = 0; start < text.size();) {
		auto end = text.find(L'\n', start);
		if (end == std::wstring_view::npos)
			end = text.size();
		if (end > start)
			args.emplace_back(text.substr(start, end - start));
		start = end + 1;
	}
	if (IsIconic())
		ShowWindow(SW_RESTORE);
	::SetForegroundWindow(m_hWnd);
	// (after the sender is answered: it isn't kept waiting while the pages open)
	m_Args = std::move(args);
	PostMessage(WM_OPEN_ARGS);
	return TRUE;
}

LRESULT CMainFrame::OnRestoreTabs(UINT, WPARAM, LPARAM, BOOL&) {
	auto pane = ActivePane();
	if (!m_Db.IsOpen() || !pane)
		return 0;
	// a line each: name<tab>section, or ?flags<tab>query (a search)
	auto& settings = AppSettings::Get();
	auto text = settings.OpenTabs();
	int savedActive = settings.ActiveTab(), active = 0, index = 0;
	std::vector<CPagePane::Entry> entries;
	for (size_t start = 0; start < text.size(); index++) {
		auto end = text.find(L'\n', start);
		if (end == std::wstring::npos)
			end = text.size();
		std::wstring_view line(text.data() + start, end - start);
		start = end + 1;
		CPagePane::Entry entry;
		if (line.starts_with(L'?')) {
			entry.SearchFlags = SearchDefault;
			auto tab = line.find(L'\t');
			if (tab == 2 && line[1] >= L'0' && line[1] <= L'3') {
				entry.SearchFlags = line[1] - L'0';
				entry.Query = line.substr(3);
			}
			else
				entry.Query = line.substr(1);
		}
		else if (auto tab = line.find(L'\t'); tab != std::wstring_view::npos)
			entry.PageId = m_Db.Resolve(line.substr(0, tab), line.substr(tab + 1));
		if (entry.PageId == 0 && entry.Query.empty())
			continue;
		if (index == savedActive)
			active = (int)entries.size();
		entries.push_back(std::move(entry));
	}
	if (entries.empty())
		return 0;
	// the first in the tab there is (the start page), the others in tabs of their own
	ShowEntry(*pane, entries[0], true);
	for (size_t i = 1; i < entries.size(); i++)
		ShowEntry(*NewTab(), entries[i], true);
	m_Tabs.SetActivePage(active);
	return 0;
}

void CMainFrame::SaveTabs() {
	std::wstring text;
	int saved = 0, active = 0;
	for (int i = 0; i < m_Tabs.GetPageCount(); i++) {
		auto pane = PaneAt(i);
		auto page = pane->PageId ? m_Db.GetPage(pane->PageId) : std::nullopt;
		if (page)
			text += page->Name + L'\t' + page->Section + L'\n';
		else if (!pane->Query.empty())
			text += L'?' + std::to_wstring(pane->SearchFlags) + L'\t' + pane->Query + L'\n';
		else
			continue;       // a start page
		if (i == m_Tabs.GetActivePage())
			active = saved;
		saved++;
	}
	auto& settings = AppSettings::Get();
	settings.OpenTabs(text);
	settings.ActiveTab(active);
}

bool CMainFrame::OpenDatabase(PCWSTR path, bool quiet) {
	std::wstring error;
	if (!m_Db.Open(path, error)) {
		if (!quiet)
			AtlMessageBox(m_hWnd, (L"Failed to open " + std::wstring(path) + L"\n\n" + error).c_str(), IDR_MAINFRAME, MB_ICONERROR);
		return false;
	}
	// the tabs' pages are of the database that was open: they go
	m_Tabs.RemoveAllPages();
	m_Index.SetEntries(m_Db.LoadEntries());
	NewTab();
	return true;
}

void CMainFrame::ShowWelcome(CPagePane& pane) {
	std::wstring text = L"# ManBrowser\n\n";
	if (m_Db.IsOpen()) {
		text += L"**" + m_Db.Meta("pages") + L"** pages and **" + m_Db.Meta("aliases") + L"** aliases";
		auto os = m_Db.Meta("os");
		if (!os.empty())
			text += L" from " + os;
		text += L", built " + m_Db.Meta("created").substr(0, 10) + L".\n\n";
		text += L"Pick a page in the index, or type part of a name in the filter (**Ctrl+L**) and press **Enter**.\n\n";
		text += L"| Keys | |\n|---|---|\n"
			L"| Ctrl+L | Filter the index |\n"
			L"| Ctrl+Shift+F | Search all pages (in a new tab) |\n"
			L"| Ctrl+G | Go to a section of the page |\n"
				L"| Ctrl+D | Add the page to the favorites (or remove it) |\n"
			L"| Ctrl+Shift+C | Copy the page's name, such as fork(2) |\n"
			L"| Ctrl+S, Ctrl+P | Export the page (Markdown, HTML, text), print it |\n"
			L"| Ctrl+click, middle click, Ctrl+Enter | Open the index's page in a new tab |\n"
			L"| Ctrl+click | Open a link in a new tab |\n"
			L"| Ctrl+T, Ctrl+W, middle click | New tab, close the tab |\n"
			L"| Ctrl+Tab, Ctrl+Shift+Tab | Next tab, previous tab |\n"
			L"| Ctrl+F, F3, Shift+F3 | Find in the page |\n"
			L"| Alt+Left, Alt+Right | Back, Forward (in the tab) |\n"
			L"| Ctrl+Plus, Ctrl+Minus, Ctrl+0 | Zoom |\n";
		pane.Status = m_Db.Path();
	}
	else {
		text += L"No man page database is open.\n\n"
			L"Download `ManBrowser.zip` from the [releases](https://github.com/zodiacon/ManBrowser/releases): it has "
			L"`mandb.sqlite`, the pages of Ubuntu. Or build a database from the pages of your own Linux (WSL works) with "
			L"the script in the repository's `tools` folder:\n\n"
			L"```sh\npython3 build_mandb.py -o mandb.sqlite\n```\n\n"
			L"Then put `mandb.sqlite` next to `ManBrowser.exe`, or open it with **File > Open Database** (**Ctrl+O**).\n";
		pane.Status = L"No database";
	}
	pane.ShowText(text.c_str());
	pane.PageId = 0;
	pane.Query.clear();
	if (int i = TabIndexOf(pane); i >= 0) {
		m_Tabs.SetPageTitle(i, L"Start");
		m_Tabs.SetPageImage(i, -1);
	}
	if (&pane == ActivePane())
		UpdateActiveTab();
}

LRESULT CMainFrame::OnOpenDatabase(WORD, WORD, HWND, BOOL&) {
	CFileDialog dlg(TRUE, L"sqlite", nullptr, OFN_FILEMUSTEXIST | OFN_HIDEREADONLY,
		L"Man page databases (*.sqlite)\0*.sqlite\0All files (*.*)\0*.*\0", m_hWnd);
	if (dlg.DoModal() != IDOK)
		return 0;
	if (OpenDatabase(dlg.m_szFileName, false))
		AppSettings::Get().DatabasePath(dlg.m_szFileName);
	return 0;
}

//
// the tabs
//

// a tab with the start page, made the active one
CPagePane* CMainFrame::NewTab() {
	auto pane = new CPagePane(*this);       // (deleted by its window, when the tab is closed)
	pane->Create(m_Tabs, rcDefault, nullptr, WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS);
	pane->SetFont(m_Font);
	pane->View().SetZoom(m_Zoom);
	ApplyTextFont(pane->View());
	ShowWelcome(*pane);
	m_Tabs.AddPage(*pane, L"Start", -1, pane);
	return pane;
}

CPagePane* CMainFrame::PaneAt(int index) const {
	return static_cast<CPagePane*>(m_Tabs.GetPageData(index));
}

CPagePane* CMainFrame::ActivePane() const {
	int index = m_Tabs.IsWindow() ? m_Tabs.GetActivePage() : -1;
	return index < 0 ? nullptr : PaneAt(index);
}

int CMainFrame::TabIndexOf(CPagePane const& pane) const {
	for (int i = 0; i < m_Tabs.GetPageCount(); i++)
		if (PaneAt(i) == &pane)
			return i;
	return -1;
}

// the last tab isn't closed: it goes back to the start page
void CMainFrame::CloseTab(int index) {
	if (index < 0 || index >= m_Tabs.GetPageCount())
		return;
	if (m_Tabs.GetPageCount() > 1) {
		m_Tabs.RemovePage(index);
		return;
	}
	auto pane = PaneAt(index);
	pane->History.clear();
	pane->HistoryPos = -1;
	ShowWelcome(*pane);
}

LRESULT CMainFrame::OnTabActivated(int, LPNMHDR, BOOL&) {
	UpdateActiveTab();
	return 0;
}

LRESULT CMainFrame::OnTabCloseButton(int, LPNMHDR hdr, BOOL&) {
	if (m_Tabs.GetPageCount() > 1)
		return 0;       // the tab view closes it
	CloseTab((int)hdr->idFrom);
	return 1;
}

LRESULT CMainFrame::OnTabContextMenu(int, LPNMHDR hdr, BOOL&) {
	auto cmi = reinterpret_cast<TBVCONTEXTMENUINFO*>(hdr);
	int index = (int)cmi->hdr.idFrom;
	bool onTab = index >= 0 && index < m_Tabs.GetPageCount();
	CMenu menu;
	menu.CreatePopupMenu();
	menu.AppendMenu(MF_STRING, ID_FILE_NEWTAB, L"&New Tab\tCtrl+T");
	if (onTab) {
		if (PaneAt(index)->PageId)
			menu.AppendMenu(MF_STRING, ID_EDIT_COPYNAME, L"Copy Page &Name");
		menu.AppendMenu(MF_SEPARATOR);
		menu.AppendMenu(MF_STRING, ID_FILE_CLOSETAB, L"&Close Tab\tCtrl+W");
		menu.AppendMenu(MF_STRING | (m_Tabs.GetPageCount() > 1 ? 0 : MF_GRAYED), ID_TAB_CLOSEOTHERS, L"Close &Other Tabs");
	}
	switch (TrackMenu(menu, cmi->pt)) {
		case ID_FILE_NEWTAB:
			NewTab();
			break;
		case ID_FILE_CLOSETAB:
			CloseTab(index);
			break;
		case ID_EDIT_COPYNAME:
			CopyPageName(PaneAt(index));
			break;
		case ID_TAB_CLOSEOTHERS:
			for (int i = m_Tabs.GetPageCount() - 1; i >= 0; i--)
				if (i != index)
					m_Tabs.RemovePage(i);
			break;
	}
	return 0;
}

LRESULT CMainFrame::OnNewTab(WORD, WORD, HWND, BOOL&) {
	NewTab();
	m_Index.FocusFilter();      // what to show in it
	return 0;
}

LRESULT CMainFrame::OnCloseTab(WORD, WORD, HWND, BOOL&) {
	CloseTab(m_Tabs.GetActivePage());
	return 0;
}

void CMainFrame::UpdateActiveTab() {
	auto pane = ActivePane();
	if (!pane)
		return;
	if (pane->PageId) {
		SetWindowText((std::wstring(m_Tabs.GetPageTitle(m_Tabs.GetActivePage())) + L" - ManBrowser").c_str());
		m_Index.SelectPage(pane->PageId);
	}
	else if (!pane->Query.empty())
		SetWindowText((L"Search: " + pane->Query + L" - ManBrowser").c_str());
	else
		SetWindowText(L"ManBrowser");
	SetStatus(pane->Status.c_str());
}

//
// navigation
//

void CMainFrame::ShowPage(CPagePane& pane, int pageId, bool addToHistory) {
	auto page = m_Db.GetPage(pageId);
	if (!page)
		return;
	pane.ShowPage(*page);
	pane.PageId = pageId;
	pane.Query.clear();
	AddRecent(*page);
	if (addToHistory)
		AddToHistory(pane);

	auto title = page->Name + L"(" + page->Section + L")";
	pane.Status = title;
	if (!page->Summary.empty())
		pane.Status += L" — " + page->Summary;
	if (!page->Package.empty())
		pane.Status += L"    [package: " + page->Package + L"]";
	if (int i = TabIndexOf(pane); i >= 0) {
		m_Tabs.SetPageTitle(i, title.c_str());
		m_Tabs.SetPageImage(i, SectionIcons::Image(page->Kind, page->Section));
	}
	if (&pane == ActivePane())
		UpdateActiveTab();
}

void CMainFrame::AddToHistory(CPagePane& pane) {
	CPagePane::Entry entry{ pane.PageId, pane.Query, pane.Query.empty() ? 0 : pane.SearchFlags };
	if (pane.HistoryPos >= 0 && pane.History[pane.HistoryPos] == entry)
		return;
	pane.History.resize(pane.HistoryPos + 1);
	pane.History.push_back(std::move(entry));
	pane.HistoryPos = (int)pane.History.size() - 1;
}

void CMainFrame::ShowEntry(CPagePane& pane, CPagePane::Entry const& entry, bool addToHistory) {
	if (!entry.Query.empty())
		ShowSearch(pane, entry.Query, entry.SearchFlags, addToHistory);
	else if (entry.PageId)
		ShowPage(pane, entry.PageId, addToHistory);
}

// in the active tab, or in a new one
CPagePane* CMainFrame::OpenPage(int pageId, bool newTab) {
	auto pane = newTab ? nullptr : ActivePane();
	if (!pane)
		pane = NewTab();
	ShowPage(*pane, pageId, true);
	return pane;
}

//
// searching all the pages
//

// text as itself in Markdown (no emphasis, links, HTML...)
std::wstring CMainFrame::EscapeMarkdown(std::wstring_view text) {
	std::wstring result;
	result.reserve(text.size() + 8);
	for (auto c : text) {
		if (wcschr(L"\\`*_[]<>#|~!&", c))
			result += L'\\';
		result += c;
	}
	return result;
}

// A snippet (of a page's Markdown, around the matches) as text: the page's own marks go (emphasis, code, the targets of
// links), the matches are bold, and nothing at its start makes it a list, a heading or a rule.
std::wstring CMainFrame::SnippetToMarkdown(std::wstring_view snippet) {
	std::wstring out;
	for (size_t i = 0; i < snippet.size(); i++) {
		auto c = snippet[i];
		if (c == L']' && i + 1 < snippet.size() && snippet[i + 1] == L'(') {
			// a link's target, (man:fork(2)): to its closing parenthesis
			int depth = 0;
			for (i++; i < snippet.size(); i++) {
				if (snippet[i] == L'(')
					depth++;
				else if (snippet[i] == L')' && --depth == 0)
					break;
			}
			continue;
		}
		if (c == ManDatabase::SnippetMatchStart || c == ManDatabase::SnippetMatchEnd) {
			out += L"**";
			continue;
		}
		if (wcschr(L"*`#>|[]\\", c))
			continue;
		if (iswspace(c)) {
			if (!out.empty() && out.back() != L' ')
				out += L' ';
			continue;
		}
		if (wcschr(L"_<~&!", c))
			out += L'\\';
		out += c;
	}
	if (!out.empty() && wcschr(L"-+=", out[0]))
		out.insert(0, 1, L'\\');
	size_t digits = 0;
	while (digits < out.size() && iswdigit(out[digits]))
		digits++;
	if (digits > 0 && digits < out.size() && (out[digits] == L'.' || out[digits] == L')'))
		out.insert(digits, 1, L'\\');
	return out;
}

// the pages that match, as a page of links: the best first, each with its summary and the text around the matches
void CMainFrame::ShowSearch(CPagePane& pane, std::wstring const& query, int flags, bool addToHistory) {
	int const MaxHits = 200;
	auto results = m_Db.Search(query, flags, MaxHits);
	auto q = EscapeMarkdown(query);
	std::wstring how = (flags & SearchWholeWords) ? L"whole words" : L"anywhere in words";
	how += (flags & SearchIgnoreCase) ? L", any case" : L", this case";
	std::wstring md = L"# Search results\n\n";
	if (!results.Error.empty()) {
		md += L"The search failed: " + EscapeMarkdown(results.Error) + L"\n";
		pane.Status = results.Error;
	}
	else if (results.Total == 0) {
		md += L"No pages match **" + q + L"** (" + how + L").\n\n"
			L"Every word must be in a page. Put a phrase in quotes (`\"file descriptor\"`); with whole words, end a word "
			L"with `*` for the words that start with it (`sock*`).\n";
		pane.Status = L"No pages match " + query;
	}
	else {
		auto count = std::format(L"{} {}", results.Total, results.Total == 1 ? L"page matches" : L"pages match");
		md += L"**" + count + L"** **" + q + L"** (" + how;
		if ((int)results.Hits.size() < results.Total)
			md += std::format(L"; the first {} are listed", results.Hits.size());
		md += L").\n\n";
		for (auto const& hit : results.Hits) {
			auto title = hit.Name + L"(" + hit.Section + L")";
			md += L"**[" + EscapeMarkdown(title) + L"](man:" + title + L")**";
			if (!hit.Summary.empty())
				md += L" — " + EscapeMarkdown(hit.Summary);
			auto snippet = SnippetToMarkdown(hit.Snippet);
			if (!snippet.empty())
				md += L"\\\n" + snippet;
			md += L"\n\n";
		}
		pane.Status = count + L" " + query;
	}
	pane.ShowText(md.c_str());
	pane.PageId = 0;
	pane.Query = query;
	pane.SearchFlags = flags;
	if (addToHistory)
		AddToHistory(pane);
	if (int i = TabIndexOf(pane); i >= 0) {
		m_Tabs.SetPageTitle(i, (L"Search: " + query).c_str());
		m_Tabs.SetPageImage(i, -1);
	}
	if (&pane == ActivePane())
		UpdateActiveTab();
}

// the results in a new tab; the dialog starts with the last search
LRESULT CMainFrame::OnEditSearch(WORD, WORD, HWND, BOOL&) {
	if (!m_Db.IsOpen())
		return 0;
	auto& settings = AppSettings::Get();
	CSearchDlg dlg(settings.SearchText(), settings.SearchFlags());
	if (dlg.DoModal(m_hWnd) != IDOK)
		return 0;
	settings.SearchText(dlg.Query());
	settings.SearchFlags(dlg.Flags());
	CWaitCursor wait;   // (anywhere in words: all the pages' text, most of a second)
	auto pane = NewTab();
	ShowSearch(*pane, dlg.Query(), dlg.Flags(), true);
	pane->View().SetFocus();
	return 0;
}

LRESULT CMainFrame::OnGoSection(WORD, WORD, HWND, BOOL&) {
	if (auto pane = ActivePane())
		pane->FocusSections();
	return 0;
}

void CMainFrame::OnIndexSelect(ManEntry const& entry) {
	auto pane = ActivePane();
	if (!pane || entry.PageId != pane->PageId)
		OpenPage(entry.PageId, false);
}

void CMainFrame::OnIndexOpenInNewTab(ManEntry const& entry) {
	OpenPage(entry.PageId, true);
}

bool CMainFrame::OnLinkClick(CPagePane& pane, PCWSTR url, bool newTab) {
	std::wstring_view link(url);
	if (link.starts_with(L"man:")) {
		// man:NAME(SECTION)
		auto ref = link.substr(4);
		auto open = ref.rfind(L'(');
		std::wstring_view name = ref, section;
		if (open != std::wstring_view::npos && ref.ends_with(L')')) {
			name = ref.substr(0, open);
			section = ref.substr(open + 1, ref.size() - open - 2);
		}
		if (int id = m_Db.Resolve(name, section)) {
			// from the results of a search (the query, before the tab shows another page)
			auto terms = ManDatabase::QueryTerms(pane.Query);
			int searchFlags = pane.SearchFlags;
			CPagePane* target = &pane;
			if (newTab)
				target = OpenPage(id, true);
			else
				ShowPage(pane, id, true);
			// the first of the query's words the page has in its text, found
			for (auto term : terms) {
				bool prefix = term.size() > 1 && term.back() == L'*';
				if (prefix)
					term.pop_back();
				int findFlags = ((searchFlags & SearchWholeWords) && !prefix ? MDVFF_WHOLEWORD : 0) |
					((searchFlags & SearchIgnoreCase) ? 0 : MDVFF_MATCHCASE);
				target->SetFindText(term.c_str(), findFlags);
				if (target->MatchCount() > 0)
					break;
			}
		}
		else {
			::MessageBeep(MB_ICONWARNING);
			SetStatus((L"No page for " + std::wstring(ref) + L" in this database").c_str());
		}
		return true;
	}
	if (link.starts_with(L"http://") || link.starts_with(L"https://") || link.starts_with(L"mailto:") || link.starts_with(L"ftp://")) {
		::ShellExecute(m_hWnd, L"open", url, nullptr, nullptr, SW_SHOWNORMAL);
		return true;
	}
	return false;       // #anchors: the view scrolls
}

void CMainFrame::OnHotLink(PCWSTR url) {
	auto pane = ActivePane();
	SetStatus(url ? url : pane ? pane->Status.c_str() : L"");
}

LRESULT CMainFrame::OnGoBack(WORD, WORD, HWND, BOOL&) {
	if (auto pane = ActivePane(); pane && pane->HistoryPos > 0) {
		pane->HistoryPos--;
		ShowEntry(*pane, pane->History[pane->HistoryPos], false);
	}
	return 0;
}

LRESULT CMainFrame::OnGoForward(WORD, WORD, HWND, BOOL&) {
	if (auto pane = ActivePane(); pane && pane->HistoryPos + 1 < (int)pane->History.size()) {
		pane->HistoryPos++;
		ShowEntry(*pane, pane->History[pane->HistoryPos], false);
	}
	return 0;
}

LRESULT CMainFrame::OnGoIndex(WORD, WORD, HWND, BOOL&) {
	m_Index.FocusFilter();
	return 0;
}

//
// edit and view
//

bool CMainFrame::FocusIsEdit() const {
	// RealGetWindowClass: the filter and find boxes are ATL superclasses of Edit ("ATL:...")
	WCHAR name[16];
	auto focus = ::GetFocus();
	return focus && ::RealGetWindowClass(focus, name, _countof(name)) && ::_wcsicmp(name, WC_EDIT) == 0;
}

LRESULT CMainFrame::OnEditCopy(WORD, WORD, HWND, BOOL&) {
	if (FocusIsEdit())
		::SendMessage(::GetFocus(), WM_COPY, 0, 0);
	else if (auto pane = ActivePane())
		pane->View().Copy();
	return 0;
}

LRESULT CMainFrame::OnEditSelectAll(WORD, WORD, HWND, BOOL&) {
	if (FocusIsEdit())
		::SendMessage(::GetFocus(), EM_SETSEL, 0, -1);
	else if (auto pane = ActivePane())
		pane->View().SelectAll();
	return 0;
}

// the name of the tab's page, fork(2), on the clipboard
bool CMainFrame::CopyPageName(CPagePane const* pane) {
	auto page = pane && pane->PageId ? m_Db.GetPage(pane->PageId) : std::nullopt;
	if (!page) {
		::MessageBeep(MB_OK);
		return false;
	}
	auto name = page->Name + L"(" + page->Section + L")";
	if (!CopyTextToClipboard(m_hWnd, name))
		return false;
	SetStatus((L"Copied " + name).c_str());
	return true;
}

LRESULT CMainFrame::OnEditCopyName(WORD, WORD, HWND, BOOL&) {
	CopyPageName(ActivePane());
	return 0;
}

//
// export and print
//

namespace {
	std::string ToUtf8(std::wstring_view s) {
		std::string utf8;
		if (!s.empty()) {
			int n = ::WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
			utf8.resize(n);
			::WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), utf8.data(), n, nullptr, nullptr);
		}
		return utf8;
	}

	bool WriteUtf8File(std::wstring const& path, std::wstring_view text) {
		auto utf8 = ToUtf8(text);
		HANDLE hFile = ::CreateFile(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (hFile == INVALID_HANDLE_VALUE)
			return false;
		DWORD written = 0;
		bool ok = ::WriteFile(hFile, utf8.data(), (DWORD)utf8.size(), &written, nullptr) && written == utf8.size();
		::CloseHandle(hFile);
		return ok;
	}

	// a name made fit for a file's: what Windows doesn't allow becomes _
	std::wstring SafeFileName(std::wstring name) {
		for (auto& ch : name)
			if (ch < 32 || wcschr(L"\\/:*?\"<>|", ch))
				ch = L'_';
		return name;
	}

	// for a link's address: UTF-8, %XX but for letters, digits and ._~+-
	std::wstring PercentEncode(std::wstring_view s) {
		std::wstring out;
		for (unsigned char b : ToUtf8(s)) {
			if (isalnum(b) || strchr("._~+-", b))
				out += (wchar_t)b;
			else
				out += std::format(L"%{:02X}", b);
		}
		return out;
	}

	// the man:NAME(SECTION) links (re's first two groups) to NAME.SECTION.ext, the export of that page beside this one;
	// before and after: what the link's address is between
	std::wstring RewriteManLinks(std::wstring const& text, std::wregex const& re, PCWSTR before, PCWSTR ext, PCWSTR after) {
		std::wstring out;
		auto last = text.cbegin();
		for (std::wsregex_iterator it(text.cbegin(), text.cend(), re), end; it != end; ++it) {
			auto& m = *it;
			out.append(last, m[0].first);
			out += before + PercentEncode(SafeFileName(m[1].str() + L"." + m[2].str())) + ext + after;
			last = m[0].second;
		}
		out.append(last, text.cend());
		return out;
	}

	// all of the view, as HTML or plain text (through its selection, put back after)
	CString WholeView(CMarkdownViewCtrl& view, bool html) {
		bool hadSelection = view.HasSelection() != FALSE;
		size_t anchor, caret;
		view.GetSelection(anchor, caret);
		view.SelectAll();
		CString text = html ? view.GetSelectedHtml() : view.GetSelectedText();
		if (hadSelection)
			view.SetSelection(anchor, caret);
		else
			view.ClearSelection();
		return text;
	}

	std::wstring HtmlEscape(std::wstring_view s) {
		std::wstring out;
		for (auto ch : s) {
			switch (ch) {
				case L'&': out += L"&amp;"; break;
				case L'<': out += L"&lt;"; break;
				case L'>': out += L"&gt;"; break;
				case L'"': out += L"&quot;"; break;
				default: out += ch; break;
			}
		}
		return out;
	}

	// a font's name for CSS, quoted, then a comma (nothing for none)
	std::wstring CssFont(std::wstring const& name) {
		if (name.empty())
			return {};
		std::wstring out = L"\"";
		for (auto ch : name)
			if (ch != L'"' && ch != L'\\' && ch != L'<')
				out += ch;
		return out + L"\", ";
	}
}

void CMainFrame::PageNames(CPagePane const& pane, std::wstring& title, std::wstring& fileName) const {
	if (auto page = pane.PageId ? m_Db.GetPage(pane.PageId) : std::nullopt) {
		title = page->Name + L"(" + page->Section + L")";
		fileName = SafeFileName(page->Name + L"." + page->Section);
	}
	else if (!pane.Query.empty()) {
		title = L"Search: " + pane.Query;
		fileName = L"search";
	}
	else {
		title = fileName = L"ManBrowser";
	}
}

// a page of its own: the view's HTML, styled close to the view (its fonts), for the screen and for paper. The
// man: links lead to NAME.SECTION.html beside it (pages exported to one folder link to each other). print: it prints
// itself once it's loaded
std::wstring CMainFrame::PageHtml(CPagePane& pane, bool print) const {
	std::wstring title, fileName;
	PageNames(pane, title, fileName);
	static std::wregex const manLink(LR"re(href="man:([^"(]+)\(([^")]+)\)")re");
	auto body = RewriteManLinks(std::wstring(WholeView(pane.View(), true)), manLink, L"href=\"", L".html", L"\"");

	auto& settings = AppSettings::Get();
	std::wstring html = L"<!doctype html>\n<html lang=\"en\">\n<head>\n<meta charset=\"utf-8\">\n"
		L"<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n"
		L"<meta name=\"generator\" content=\"ManBrowser\">\n<title>" + HtmlEscape(title) + L"</title>\n<style>\n"
		L"body { font: 11pt/1.5 " + CssFont(settings.FontName()) + L"\"Segoe UI\", system-ui, sans-serif; color: #1f2328; "
		L"max-width: 52em; margin: 2em auto; padding: 0 1em; }\n"
		L"code, pre, kbd { font-family: " + CssFont(settings.CodeFontName()) + L"\"Cascadia Mono\", Consolas, monospace; "
		L"font-size: 0.92em; }\n"
		L"pre { background: #f6f8fa; padding: 0.75em 1em; border-radius: 6px; overflow-x: auto; }\n"
		L"pre code { font-size: 1em; }\n"
		L":not(pre) > code { background: #eff1f3; padding: 0.1em 0.3em; border-radius: 4px; }\n"
		L"h1, h2, h3, h4 { line-height: 1.25; }\n"
		L"h2 { border-bottom: 1px solid #d8dee4; padding-bottom: 0.2em; }\n"
		L"table { border-collapse: collapse; margin: 1em 0; }\n"
		L"th, td { border: 1px solid #d0d7de; padding: 0.3em 0.6em; vertical-align: top; text-align: left; }\n"
		L"blockquote { margin: 0 0 1em; padding: 0 1em; color: #59636e; border-left: 0.25em solid #d0d7de; }\n"
		L"a { color: #0969da; }\n"
		L"@media print {\n"
		L"  body { margin: 0; max-width: none; font-size: 10pt; }\n"
		L"  pre { white-space: pre-wrap; break-inside: avoid; }\n"
		L"  table { break-inside: avoid; }\n"
		L"  h1, h2, h3, h4 { break-after: avoid; }\n"
		L"  a { color: inherit; text-decoration: none; }\n"
		L"}\n</style>\n</head>\n<body>\n" + body + L"</body>\n";
	if (print)
		html += L"<script>addEventListener(\"load\", () => print());</script>\n";
	return html + L"</html>\n";
}

// File > Export Page: Markdown (the page's source, its man: links to NAME.SECTION.md), HTML or plain text
LRESULT CMainFrame::OnFileExport(WORD, WORD, HWND, BOOL&) {
	auto pane = ActivePane();
	if (!pane)
		return 0;
	static PCWSTR const extensions[] = { L"md", L"html", L"txt" };
	auto& settings = AppSettings::Get();
	int format = std::clamp(settings.ExportFormat(), 1, 3);
	std::wstring title, fileName;
	PageNames(*pane, title, fileName);
	fileName += L".";
	fileName += extensions[format - 1];

	CFileDialog dlg(FALSE, extensions[format - 1], fileName.c_str(), OFN_OVERWRITEPROMPT | OFN_HIDEREADONLY | OFN_PATHMUSTEXIST,
		L"Markdown (*.md)\0*.md;*.markdown\0HTML (*.html)\0*.html;*.htm\0Plain text (*.txt)\0*.txt\0", m_hWnd);
	dlg.m_ofn.nFilterIndex = format;
	if (dlg.DoModal() != IDOK)
		return 0;
	std::wstring path = dlg.m_szFileName;
	format = std::clamp((int)dlg.m_ofn.nFilterIndex, 1, 3);
	// an extension typed says the format, over the list's
	if (auto dot = path.find_last_of(L".\\"); dot != std::wstring::npos && path[dot] == L'.') {
		auto ext = path.c_str() + dot;
		if (!_wcsicmp(ext, L".md") || !_wcsicmp(ext, L".markdown"))
			format = 1;
		else if (!_wcsicmp(ext, L".html") || !_wcsicmp(ext, L".htm"))
			format = 2;
		else if (!_wcsicmp(ext, L".txt"))
			format = 3;
	}
	settings.ExportFormat(format);

	std::wstring text;
	switch (format) {
		case 1: {
			static std::wregex const manLink(LR"(\]\(man:([^()\s]+)\(([^()\s]+)\)\))");
			text = RewriteManLinks(std::wstring(pane->View().GetText()), manLink, L"](", L".md", L")");
			break;
		}
		case 2: text = PageHtml(*pane, false); break;
		default: text = WholeView(pane->View(), false); break;
	}
	if (!WriteUtf8File(path, text)) {
		AtlMessageBox(m_hWnd, std::format(L"Can't write {}.", path).c_str(), IDR_MAINFRAME, MB_ICONERROR);
		return 0;
	}
	SetStatus((L"Exported " + title + L" to " + path).c_str());
	return 0;
}

// File > Print: the page as HTML, in a temporary file opened in the web browser, which prints it (its print dialog: a
// printer, or a PDF)
LRESULT CMainFrame::OnFilePrint(WORD, WORD, HWND, BOOL&) {
	auto pane = ActivePane();
	if (!pane)
		return 0;
	std::wstring title, fileName;
	PageNames(*pane, title, fileName);
	WCHAR temp[MAX_PATH];
	if (!::GetTempPath(_countof(temp), temp))
		return 0;
	std::wstring folder = std::wstring(temp) + L"ManBrowser";
	::CreateDirectory(folder.c_str(), nullptr);
	auto path = folder + L"\\" + fileName + L".html";
	if (!WriteUtf8File(path, PageHtml(*pane, true))) {
		AtlMessageBox(m_hWnd, std::format(L"Can't write {}.", path).c_str(), IDR_MAINFRAME, MB_ICONERROR);
		return 0;
	}
	if ((INT_PTR)::ShellExecute(m_hWnd, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL) <= 32) {
		AtlMessageBox(m_hWnd, L"No web browser opened the page to print it.", IDR_MAINFRAME, MB_ICONERROR);
		return 0;
	}
	SetStatus((L"Opened " + title + L" in the web browser to print").c_str());
	return 0;
}

LRESULT CMainFrame::OnEditFind(WORD, WORD, HWND, BOOL&) {
	if (auto pane = ActivePane())
		pane->FocusFind();
	return 0;
}

LRESULT CMainFrame::OnEditFindNext(WORD, WORD id, HWND, BOOL&) {
	if (auto pane = ActivePane())
		pane->FindNext(id == ID_EDIT_FINDPREV);
	return 0;
}

LRESULT CMainFrame::OnZoom(WORD, WORD id, HWND, BOOL&) {
	switch (id) {
		case ID_VIEW_ZOOMIN: m_Zoom = std::min(400, m_Zoom + 10); break;
		case ID_VIEW_ZOOMOUT: m_Zoom = std::max(25, m_Zoom - 10); break;
		default: m_Zoom = 100; break;
	}
	for (int i = 0; i < m_Tabs.GetPageCount(); i++)
		PaneAt(i)->View().SetZoom(m_Zoom);
	return 0;
}

LRESULT CMainFrame::OnViewToolBar(WORD, WORD, HWND, BOOL&) {
	auto& settings = AppSettings::Get();
	bool show = !settings.ViewToolBar();
	settings.ViewToolBar(show);
	CReBarCtrl rebar(m_hWndToolBar);
	rebar.ShowBand(rebar.IdToIndex(ATL_IDW_BAND_FIRST), show);
	UISetCheck(ID_VIEW_TOOLBAR, show);
	UpdateLayout();
	return 0;
}

LRESULT CMainFrame::OnViewStatusBar(WORD, WORD, HWND, BOOL&) {
	auto& settings = AppSettings::Get();
	bool show = !settings.ViewStatusBar();
	settings.ViewStatusBar(show);
	::ShowWindow(m_hWndStatusBar, show ? SW_SHOWNOACTIVATE : SW_HIDE);
	UISetCheck(ID_VIEW_STATUS_BAR, show);
	UpdateLayout();
	return 0;
}

LRESULT CMainFrame::OnOptionsDarkMode(WORD, WORD, HWND, BOOL&) {
	auto& settings = AppSettings::Get();
	bool dark = !settings.DarkMode();
	settings.DarkMode(dark);
	if (!WTLHelper::SwitchToMode(dark ? DarkModeKind::Dark : DarkModeKind::Light, m_hWnd))
		WTLHelper::ApplyMode(m_hWnd);
	UISetCheck(ID_OPTIONS_DARKMODE, dark);
	InitMenu(m_Dpi);	// (the icons are drawn on the menu's background)
	DrawMenuBar();
	return 0;
}

// the face and size of the pages' text, and the face of their code (its size follows the text's); the view's own
// when none was chosen
void CMainFrame::ApplyTextFont(CMarkdownViewCtrl& view) {
	auto& settings = AppSettings::Get();
	MDVSTYLE style{};
	style.mask = MDVSM_FONT | MDVSM_FONTSIZE | MDVSM_CODEFONT;
	wcsncpy_s(style.szFont, settings.FontName().c_str(), _TRUNCATE);
	wcsncpy_s(style.szCodeFont, settings.CodeFontName().c_str(), _TRUNCATE);
	int size = settings.FontSize();
	style.fontSize = size > 0 ? size / 10.0f * 96 / 72 : 16;	// points to DIPs
	view.SetTextStyle(style);
}

LRESULT CMainFrame::OnOptionsFont(WORD, WORD, HWND, BOOL&) {
	auto& settings = AppSettings::Get();
	auto name = settings.FontName();
	int size = settings.FontSize() > 0 ? settings.FontSize() : 120;
	// the dialog shows the size in points from the height, at the DPI of its DC (the screen's)
	LOGFONT lf{};
	wcsncpy_s(lf.lfFaceName, name.empty() ? L"Segoe UI" : name.c_str(), _TRUNCATE);
	{
		CClientDC dc(m_hWnd);
		lf.lfHeight = -::MulDiv(size, dc.GetDeviceCaps(LOGPIXELSY), 720);
	}
	lf.lfWeight = FW_NORMAL;
	lf.lfCharSet = DEFAULT_CHARSET;
	CFontDialog dlg(&lf, CF_SCREENFONTS | CF_NOSTYLESEL | CF_NOVERTFONTS | CF_NOSCRIPTSEL | CF_LIMITSIZE, nullptr, m_hWnd);
	dlg.m_cf.nSizeMin = 6;
	dlg.m_cf.nSizeMax = 48;
	if (dlg.DoModal() != IDOK)
		return 0;
	settings.FontName(dlg.GetFaceName());
	settings.FontSize(dlg.GetSize());
	ApplyTextFonts();
	return 0;
}

void CMainFrame::ApplyTextFonts() {
	for (int i = 0; i < m_Tabs.GetPageCount(); i++)
		ApplyTextFont(PaneAt(i)->View());
}

// a monospace face only; the size is the text's (Options > Font)
LRESULT CMainFrame::OnOptionsCodeFont(WORD, WORD, HWND, BOOL&) {
	auto& settings = AppSettings::Get();
	auto name = settings.CodeFontName();
	LOGFONT lf{};
	wcsncpy_s(lf.lfFaceName, name.empty() ? L"Cascadia Mono" : name.c_str(), _TRUNCATE);
	lf.lfWeight = FW_NORMAL;
	lf.lfCharSet = DEFAULT_CHARSET;
	CCodeFontDialog dlg(&lf, m_hWnd);
	if (dlg.DoModal() != IDOK)
		return 0;
	settings.CodeFontName(dlg.GetFaceName());
	ApplyTextFonts();
	return 0;
}

LRESULT CMainFrame::OnOptionsResetFonts(WORD, WORD, HWND, BOOL&) {
	auto& settings = AppSettings::Get();
	settings.FontName(L"");
	settings.FontSize(0);
	settings.CodeFontName(L"");
	ApplyTextFonts();
	return 0;
}

void CMainFrame::SetStatus(PCWSTR text) {
	if (m_hWndStatusBar)
		::SetWindowText(m_hWndStatusBar, text);
}

LRESULT CMainFrame::OnFileExit(WORD, WORD, HWND, BOOL&) {
	PostMessage(WM_CLOSE);
	return 0;
}

//
// favorites and recent pages
//

std::vector<CMainFrame::SavedPage> CMainFrame::ParseSavedPages(std::wstring const& text) {
	std::vector<SavedPage> pages;
	for (size_t start = 0; start < text.size();) {
		auto end = text.find(L'\n', start);
		if (end == std::wstring::npos)
			end = text.size();
		std::wstring_view line(text.data() + start, end - start);
		start = end + 1;
		auto tab1 = line.find(L'\t');
		if (tab1 == std::wstring_view::npos || tab1 == 0)
			continue;
		auto tab2 = line.find(L'\t', tab1 + 1);
		SavedPage page;
		page.Name = line.substr(0, tab1);
		page.Section = line.substr(tab1 + 1, tab2 == std::wstring_view::npos ? std::wstring_view::npos : tab2 - tab1 - 1);
		if (tab2 != std::wstring_view::npos)
			page.Summary = line.substr(tab2 + 1);
		pages.push_back(std::move(page));
	}
	return pages;
}

std::wstring CMainFrame::FormatSavedPages(std::vector<SavedPage> const& pages) {
	auto clean = [](std::wstring s) {
		std::replace_if(s.begin(), s.end(), [](WCHAR c) { return c == L'\t' || c == L'\n' || c == L'\r'; }, L' ');
		return s;
	};
	std::wstring text;
	for (auto const& page : pages)
		text += clean(page.Name) + L'\t' + clean(page.Section) + L'\t' + clean(page.Summary) + L'\n';
	return text;
}

// a page shown, in any tab: the first of the recent pages
void CMainFrame::AddRecent(ManPage const& page) {
	std::erase_if(m_Recent, [&](auto const& p) { return p.Is(page); });
	m_Recent.insert(m_Recent.begin(), { page.Name, page.Section, page.Summary });
	if (m_Recent.size() > MaxRecent)
		m_Recent.resize(MaxRecent);
}

// the menu's items from position keep on: the pages ("&1 fork(2) - create a child process"), or a grayed (none)
void CMainFrame::FillSavedPagesMenu(CMenuHandle menu, int keep, std::vector<SavedPage> const& pages, UINT firstId, UINT emptyId) {
	while (menu.GetMenuItemCount() > keep)
		menu.DeleteMenu(keep, MF_BYPOSITION);
	if (pages.empty()) {
		menu.AppendMenu(MF_STRING | MF_GRAYED, emptyId, L"(none)");
		return;
	}
	for (size_t i = 0; i < pages.size(); i++) {
		auto const& page = pages[i];
		std::wstring text;
		if (i < 9)
			text = L"&" + std::to_wstring(i + 1) + L" ";
		// (an & in a name is not a mnemonic)
		for (auto c : page.Name + L"(" + page.Section + L")") {
			if (c == L'&')
				text += L'&';
			text += c;
		}
		if (!page.Summary.empty()) {
			auto summary = page.Summary.size() > 60 ? page.Summary.substr(0, 57) + L"..." : page.Summary;
			std::replace(summary.begin(), summary.end(), L'&', L'+');
			text += L"  —  " + summary;
		}
		menu.AppendMenu(MF_STRING, firstId + (UINT)i, text.c_str());
	}
}

// the Favorites menu and Go > Recent Pages, as they open
LRESULT CMainFrame::OnInitMenuPopup(UINT, WPARAM wParam, LPARAM, BOOL& bHandled) {
	bHandled = FALSE;   // (the update UI's turn too)
	CMenuHandle menu((HMENU)wParam);
	if (menu.GetMenuItemCount() == 0)
		return 0;
	auto first = menu.GetMenuItemID(0);
	if (first == ID_FAVORITES_TOGGLE) {
		auto pane = ActivePane();
		auto page = pane && pane->PageId ? m_Db.GetPage(pane->PageId) : std::nullopt;
		bool favorite = page && std::ranges::any_of(m_Favorites, [&](auto const& p) { return p.Is(*page); });
		std::wstring text = page ? (favorite ? L"&Remove " : L"&Add ") + page->Name + L"(" + page->Section + L")" +
			(favorite ? L" from Favorites" : L" to Favorites") : L"&Add to Favorites";
		text += L"\tCtrl+D";
		menu.ModifyMenu(0, MF_BYPOSITION | MF_STRING | (page ? 0 : MF_GRAYED), ID_FAVORITES_TOGGLE, text.c_str());
		FillSavedPagesMenu(menu, 2, m_Favorites, ID_FAVORITE_FIRST, ID_FAVORITES_EMPTY);
	}
	else if (first == ID_RECENT_EMPTY || (first >= ID_RECENT_FIRST && first <= ID_RECENT_LAST))
		FillSavedPagesMenu(menu, 0, m_Recent, ID_RECENT_FIRST, ID_RECENT_EMPTY);
	return 0;
}

// the page of the active tab in the favorites (at the end), or out of them
LRESULT CMainFrame::OnFavoritesToggle(WORD, WORD, HWND, BOOL&) {
	auto pane = ActivePane();
	auto page = pane && pane->PageId ? m_Db.GetPage(pane->PageId) : std::nullopt;
	if (!page) {
		::MessageBeep(MB_OK);
		return 0;
	}
	auto title = page->Name + L"(" + page->Section + L")";
	if (std::erase_if(m_Favorites, [&](auto const& p) { return p.Is(*page); }))
		SetStatus((title + L" removed from the favorites").c_str());
	else {
		m_Favorites.push_back({ page->Name, page->Section, page->Summary });
		SetStatus((title + L" added to the favorites").c_str());
	}
	AppSettings::Get().Favorites(FormatSavedPages(m_Favorites));
	return 0;
}

// a favorite or a recent page: in the active tab, or with Ctrl in a new one
LRESULT CMainFrame::OnOpenSavedPage(WORD, WORD id, HWND, BOOL&) {
	auto const& pages = id >= ID_RECENT_FIRST ? m_Recent : m_Favorites;
	size_t index = id - (id >= ID_RECENT_FIRST ? ID_RECENT_FIRST : ID_FAVORITE_FIRST);
	if (index >= pages.size())
		return 0;
	auto page = pages[index];      // (a copy: showing the page changes the recent pages)
	if (int pageId = m_Db.Resolve(page.Name, page.Section))
		OpenPage(pageId, ::GetKeyState(VK_CONTROL) < 0);
	else {
		::MessageBeep(MB_ICONWARNING);
		SetStatus((L"No page for " + page.Name + L"(" + page.Section + L") in this database").c_str());
	}
	return 0;
}

LRESULT CMainFrame::OnAppAbout(WORD, WORD, HWND, BOOL&) {
	CAboutDlg dlg(m_Db);
	dlg.DoModal(m_hWnd);
	return 0;
}
