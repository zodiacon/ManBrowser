#include "pch.h"
#include "PagePane.h"
#include "ManDatabase.h"
#include <DpiHelper.h>

LRESULT CPagePane::OnCreate(UINT, WPARAM, LPARAM, BOOL&) {
	m_Find.Create(m_hWnd, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE, IDC_FIND);
	m_Find.SetWatermark(L"Find in page (Ctrl+F)");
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
	int matchesWidth = DpiHelper::Scale(140, dpi);
	m_Find.SetWindowPos(nullptr, 0, 0, findWidth, height, SWP_NOZORDER | SWP_NOACTIVATE);
	m_MatchesRect.SetRect(findWidth + DpiHelper::Scale(8, dpi), 0, findWidth + DpiHelper::Scale(8, dpi) + matchesWidth, height);
	InvalidateRect(&m_MatchesRect);
	m_View.SetWindowPos(nullptr, 0, height + gap, rc.Width(), std::max(0, rc.Height() - height - gap), SWP_NOZORDER | SWP_NOACTIVATE);
}

void CPagePane::SetFont(HFONT hFont) {
	m_Find.SetFont(hFont);
	Layout();
}

void CPagePane::ShowPage(ManPage const& page) {
	ShowText(page.Markdown.c_str());
}

void CPagePane::ShowText(PCWSTR markdown) {
	m_View.SetText(markdown);
	UpdateMatches();
}

CString CPagePane::FindText() const {
	CString text;
	m_Find.GetWindowText(text);
	return text;
}

void CPagePane::UpdateMatches() {
	auto text = FindText();
	if (text.IsEmpty()) {
		m_View.HighlightAll(nullptr, 0);
		m_Matches.Empty();
	}
	else {
		int count = m_View.HighlightAll(text, 0);
		if (count == 0)
			m_Matches = L"No matches";
		else if (count == 1)
			m_Matches = L"1 match";
		else
			m_Matches.Format(L"%d matches", count);
	}
	InvalidateRect(&m_MatchesRect);
}

LRESULT CPagePane::OnFindChanged(WORD, WORD, HWND, BOOL&) {
	UpdateMatches();
	// find as you type: the first match from the top
	auto text = FindText();
	if (!text.IsEmpty()) {
		m_View.ClearSelection();
		m_View.Find(text, 0);
	}
	return 0;
}

void CPagePane::FindNext(bool up) {
	auto text = FindText();
	if (text.IsEmpty()) {
		FocusFind();
		return;
	}
	if (!m_View.Find(text, up ? MDVFF_UP : 0))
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
	if (man || web) {
		menu.AppendMenu(MF_STRING, ID_LINK_OPEN, man ? L"&Open Link" : L"&Open Link in Browser");
		menu.SetMenuDefaultItem(ID_LINK_OPEN);
		if (man)
			menu.AppendMenu(MF_STRING, ID_LINK_OPENNEWTAB, L"Open Link in New &Tab");
		menu.AppendMenu(MF_SEPARATOR);
	}
	menu.AppendMenu(MF_STRING | (nm->hasSelection ? 0 : MF_GRAYED), ID_EDIT_COPY, L"&Copy	Ctrl+C");
	menu.AppendMenu(MF_STRING, ID_EDIT_SELECT_ALL, L"Select &All	Ctrl+A");
	menu.AppendMenu(MF_SEPARATOR);
	menu.AppendMenu(MF_STRING, ID_EDIT_FIND, L"&Find in Page...	Ctrl+F");

	switch (m_Host.TrackMenu(menu, nm->pt)) {
		case ID_LINK_OPEN: m_Host.OnLinkClick(*this, url.c_str(), false); break;
		case ID_LINK_OPENNEWTAB: m_Host.OnLinkClick(*this, url.c_str(), true); break;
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
