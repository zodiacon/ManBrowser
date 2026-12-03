#include "pch.h"
#include "PagePane.h"
#include "ManDatabase.h"
#include <DpiHelper.h>
#include "Clipboard.h"

LRESULT CPagePane::OnCreate(UINT, WPARAM, LPARAM, BOOL&) {
	m_Find.Create(m_hWnd, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL, 0, IDC_FIND);
	m_Find.SetWatermark(L"Find in page (Ctrl+F)");
	m_Sections.Create(m_hWnd, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, 0, IDC_SECTIONS);
	m_View.Create(m_hWnd, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | WS_TABSTOP | MDVS_CENTERED, 0, IDC_VIEW);
	// a man page is source, not a readme: raw HTML (rare, and usually an example) stays text
	m_View.SetParseFlags(MDVF_NOHTML | MDVF_NOEMOJI);
	return 0;
}

LRESULT CPagePane::OnSize(UINT, WPARAM, LPARAM, BOOL&) {
	Layout();
	return 0;
}

LRESULT CPagePane::OnEraseBkgnd(UINT, WPARAM wParam, LPARAM, BOOL&) {
	CRect rc;
	GetClientRect(&rc);
	::FillRect((HDC)wParam, &rc, ::GetSysColorBrush(COLOR_WINDOW));
	return 1;
}

LRESULT CPagePane::OnPaint(UINT, WPARAM, LPARAM, BOOL&) {
	CPaintDC dc(m_hWnd);
	if (!m_Matches.IsEmpty()) {
		dc.SetBkMode(TRANSPARENT);
		dc.SetTextColor(::GetSysColor(COLOR_GRAYTEXT));
		auto old = dc.SelectFont(m_Find.GetFont());
		CRect rc(m_MatchesRect);
		dc.DrawText(m_Matches, -1, &rc, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_NOPREFIX | DT_END_ELLIPSIS);
		dc.SelectFont(old);
	}
	return 0;
}

LRESULT CPagePane::OnSetFocus(UINT, WPARAM, LPARAM, BOOL&) {
	m_View.SetFocus();
	return 0;
}

void CPagePane::Layout() {
	if (!m_Find)
		return;
	CRect rc;
	GetClientRect(&rc);
	auto dpi = DpiHelper::GetDpi(m_hWnd);
	CClientDC dc(m_Find);
	auto old = dc.SelectFont(m_Find.GetFont());
	TEXTMETRIC tm;
	dc.GetTextMetrics(&tm);
	dc.SelectFont(old);
	int height = tm.tmHeight + DpiHelper::Scale(8, dpi);
	int gap = DpiHelper::Scale(4, dpi);
	int findWidth = std::min(rc.Width() / 2, DpiHelper::Scale(320, dpi));
	int matchesWidth = DpiHelper::Scale(260, dpi);	// "123 matches, whole words, this case"
	m_Find.SetWindowPos(nullptr, 0, 0, findWidth, height, SWP_NOZORDER | SWP_NOACTIVATE);
	// the sections at the right end (the height is the dropped list's; the box itself is as high as its font makes it)
	int sectionsWidth = std::min(DpiHelper::Scale(280, dpi), rc.Width() / 3);
	m_Sections.SetWindowPos(nullptr, rc.right - sectionsWidth, 0, sectionsWidth, DpiHelper::Scale(420, dpi), SWP_NOZORDER | SWP_NOACTIVATE);
	m_MatchesRect.SetRect(findWidth + DpiHelper::Scale(8, dpi), 0, findWidth + DpiHelper::Scale(8, dpi) + matchesWidth, height);
	InvalidateRect(&m_MatchesRect);
	m_View.SetWindowPos(nullptr, 0, height + gap, rc.Width(), std::max(0, rc.Height() - height - gap), SWP_NOZORDER | SWP_NOACTIVATE);
}

void CPagePane::SetFont(HFONT hFont) {
	m_Find.SetFont(hFont);
	m_Sections.SetFont(hFont);
	Layout();
}

void CPagePane::ShowPage(ManPage const& page) {
	ShowText(page.Markdown.c_str());
}

void CPagePane::ShowText(PCWSTR markdown) {
	m_View.SetText(markdown);
	FillSections();
	UpdateMatches();
}

void CPagePane::FillSections() {
	// the page's title (the first level: shown at the top of the page) and its sections, the subsections indented
	m_Sections.ResetContent();
	MDVHEADING heading;
	int sections = 0;
	for (int i = 0; i < m_View.GetHeadingCount(); i++) {
		if (!m_View.GetHeading(i, heading))
			continue;
		if (heading.level >= 2)
			sections++;
		std::wstring text(4 * std::max(0, heading.level - 2), L' ');
		text += heading.pszText;
		m_Sections.SetItemData(m_Sections.AddString(text.c_str()), i);
	}
	m_Sections.SetCurSel(m_Sections.GetCount() > 0 ? 0 : -1);
	// (no sections: the start page, the results of a search)
	m_Sections.ShowWindow(sections > 0 ? SW_SHOWNOACTIVATE : SW_HIDE);
}

// the section the top of the view is in: the last one listed at or before the heading there
void CPagePane::SyncSection(int heading) {
	if (m_Sections.GetDroppedState())
		return;
	int sel = m_Sections.GetCount() > 0 ? 0 : -1;     // (above the first heading: the title)
	for (int i = 0; i < m_Sections.GetCount() && (int)m_Sections.GetItemData(i) <= heading; i++)
		sel = i;
	if (m_Sections.GetCurSel() != sel)
		m_Sections.SetCurSel(sel);
}

LRESULT CPagePane::OnScrolled(int, LPNMHDR hdr, BOOL&) {
	SyncSection(reinterpret_cast<NMMDVSCROLL*>(hdr)->heading);
	return 0;
}

LRESULT CPagePane::OnSectionChanged(WORD, WORD, HWND, BOOL&) {
	// (also as the arrow keys move through the dropped list: the page follows)
	if (int sel = m_Sections.GetCurSel(); sel >= 0)
		m_View.ScrollToHeading((int)m_Sections.GetItemData(sel));
	return 0;
}

LRESULT CPagePane::OnSectionsClosed(WORD, WORD, HWND, BOOL&) {
	// on with reading
	m_View.SetFocus();
	return 0;
}

void CPagePane::FocusSections() {
	if (!m_Sections.IsWindowVisible())
		return;
	m_Sections.SetFocus();
	m_Sections.ShowDropDown(TRUE);
}

CString CPagePane::FindText() const {
	CString text;
	m_Find.GetWindowText(text);
	return text;
}

void CPagePane::UpdateMatches() {
	auto text = FindText();
	m_MatchCount = 0;
	if (text.IsEmpty()) {
		m_View.HighlightAll(nullptr, 0);
		m_Matches.Empty();
	}
	else {
		int count = m_MatchCount = m_View.HighlightAll(text, m_FindFlags);
		if (count == 0)
			m_Matches = L"No matches";
		else if (count == 1)
			m_Matches = L"1 match";
		else
			m_Matches.Format(L"%d matches", count);
		if (m_FindFlags & MDVFF_WHOLEWORD)
			m_Matches += L", whole words";
		if (m_FindFlags & MDVFF_MATCHCASE)
			m_Matches += L", this case";
	}
	InvalidateRect(&m_MatchesRect);
}

LRESULT CPagePane::OnFindChanged(WORD, WORD, HWND, BOOL&) {
	// find as you type (the text changed from SetFindText's: plain text again)
	if (FindText() != m_FlagsText)
		m_FindFlags = 0;
	FindFromTop();
	return 0;
}

// every match shaded, and the first one from the top selected
void CPagePane::FindFromTop() {
	UpdateMatches();
	auto text = FindText();
	if (!text.IsEmpty()) {
		m_View.ClearSelection();
		m_View.Find(text, m_FindFlags);
	}
}

void CPagePane::SetFindText(PCWSTR text, int flags) {
	m_FindFlags = flags;
	m_FlagsText = text;
	m_Find.SetWindowText(text);
	FindFromTop();
}

void CPagePane::FindNext(bool up) {
	auto text = FindText();
	if (text.IsEmpty()) {
		FocusFind();
		return;
	}
	if (!m_View.Find(text, m_FindFlags | (up ? MDVFF_UP : 0)))
		::MessageBeep(MB_OK);
}

void CPagePane::FocusFind() {
	m_Find.SetFocus();
	m_Find.SetSelAll();
}

bool CPagePane::PreTranslateMessage(MSG* pMsg) {
	if (pMsg->hwnd != m_Find || pMsg->message != WM_KEYDOWN)
		return false;
	switch (pMsg->wParam) {
		case VK_RETURN:
			// Enter: the next match, Shift+Enter the one before (and no beep from the edit)
			FindNext(::GetKeyState(VK_SHIFT) < 0);
			return true;
		case VK_ESCAPE:
			// Escape in an empty box goes back to the page (in one with text, the box empties itself)
			if (m_Find.GetWindowTextLength() == 0) {
				m_View.SetFocus();
				return true;
			}
			break;
	}
	return false;
}

LRESULT CPagePane::OnForwardMsg(UINT, WPARAM, LPARAM lParam, BOOL&) {
	// the tab view passes the messages of the message loop to its active page
	return PreTranslateMessage(reinterpret_cast<MSG*>(lParam));
}

LRESULT CPagePane::OnLinkClick(int, LPNMHDR hdr, BOOL&) {
	// Ctrl+click: in a new tab
	auto nm = reinterpret_cast<NMMDVLINK*>(hdr);
	return nm->pszUrl && m_Host.OnLinkClick(*this, nm->pszUrl, ::GetKeyState(VK_CONTROL) < 0) ? 1 : 0;
}

LRESULT CPagePane::OnContextMenu(int, LPNMHDR hdr, BOOL&) {
	auto nm = reinterpret_cast<NMMDVCONTEXTMENU*>(hdr);
	// (the URL is the view's until its text changes, which opening the link does)
	std::wstring url = nm->hit.part == MDVHT_LINK && nm->hit.pszUrl ? nm->hit.pszUrl : L"";
	bool man = url.starts_with(L"man:");
	bool web = url.starts_with(L"http://") || url.starts_with(L"https://") || url.starts_with(L"mailto:") || url.starts_with(L"ftp://");

	CMenu menu;
	menu.CreatePopupMenu();
	menu.AppendMenu(MF_STRING | (HistoryPos > 0 ? 0 : MF_GRAYED), ID_GO_BACK, L"&Back\tAlt+Left");
	menu.AppendMenu(MF_STRING | (HistoryPos + 1 < (int)History.size() ? 0 : MF_GRAYED), ID_GO_FORWARD, L"For&ward\tAlt+Right");
	menu.AppendMenu(MF_SEPARATOR);
	if (man || web) {
		menu.AppendMenu(MF_STRING, ID_LINK_OPEN, man ? L"&Open Link" : L"&Open Link in Browser");
		menu.SetMenuDefaultItem(ID_LINK_OPEN);
		if (man)
			menu.AppendMenu(MF_STRING, ID_LINK_OPENNEWTAB, L"Open Link in New &Tab");
		menu.AppendMenu(MF_STRING, ID_LINK_COPY, man ? L"Copy &Link (Page Name)" : L"Copy &Link");
		menu.AppendMenu(MF_SEPARATOR);
	}
	menu.AppendMenu(MF_STRING | (nm->hasSelection ? 0 : MF_GRAYED), ID_EDIT_COPY, L"&Copy	Ctrl+C");
	menu.AppendMenu(MF_STRING, ID_EDIT_SELECT_ALL, L"Select &All	Ctrl+A");
	if (PageId)
		menu.AppendMenu(MF_STRING, ID_EDIT_COPYNAME, L"Copy Page &Name	Ctrl+Shift+C");
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING, ID_EDIT_FIND, L"&Find in Page...	Ctrl+F");

	switch (auto cmd = m_Host.TrackMenu(menu, nm->pt)) {
		case ID_GO_BACK:
		case ID_GO_FORWARD:
		case ID_EDIT_COPYNAME:
			// (the frame keeps the history, and knows the page's name)
			GetTopLevelParent().SendMessage(WM_COMMAND, cmd);
			break;
		case ID_LINK_OPEN: m_Host.OnLinkClick(*this, url.c_str(), false); break;
		case ID_LINK_OPENNEWTAB: m_Host.OnLinkClick(*this, url.c_str(), true); break;
		case ID_LINK_COPY:
			// man:fork(2) as fork(2), a web link as it is
			CopyTextToClipboard(m_hWnd, man ? std::wstring_view(url).substr(4) : std::wstring_view(url));
			break;
		case ID_EDIT_COPY: m_View.Copy(); break;
		case ID_EDIT_SELECT_ALL: m_View.SelectAll(); break;
		case ID_EDIT_FIND: FocusFind(); break;
	}
	return 0;
}

LRESULT CPagePane::OnLinkHot(int, LPNMHDR hdr, BOOL&) {
	m_Host.OnHotLink(reinterpret_cast<NMMDVLINK*>(hdr)->pszUrl);
	return 0;
}
