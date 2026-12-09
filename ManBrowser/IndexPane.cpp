#include "pch.h"
#include "resource.h"
#include "IndexPane.h"
#include <DpiHelper.h>
#include "SectionIcons.h"

namespace {
	// a section's first character, ordered as man orders them: 1..9, then the letters
	int ChapterOrder(WCHAR c) {
		return c >= L'0' && c <= L'9' ? c - L'0' : 100 + c;
	}

	std::wstring ToLower(std::wstring s) {
		if (!s.empty())
			::CharLowerBuffW(s.data(), (DWORD)s.size());
		return s;
	}

	// the tree items of sections have negative data, those of entries their index
	LPARAM GroupData(size_t group) {
		return -(LPARAM)group - 1;
	}
}

CString CIndexPane::SectionTitle(WCHAR chapter) {
	PCWSTR name = L"";
	switch (chapter) {
		case L'1': name = L"User Commands"; break;
		case L'2': name = L"System Calls"; break;
		case L'3': name = L"Library Functions"; break;
		case L'4': name = L"Special Files"; break;
		case L'5': name = L"File Formats"; break;
		case L'6': name = L"Games"; break;
		case L'7': name = L"Overviews and Conventions"; break;
		case L'8': name = L"System Administration"; break;
		case L'9': name = L"Kernel Routines"; break;
		case L'n': name = L"Tcl/Tk"; break;
		case L'l': name = L"Local"; break;
	}
	CString text;
	text.Format(L"%c  %s", chapter, name);
	return text;
}

LRESULT CIndexPane::OnCreate(UINT, WPARAM, LPARAM, BOOL&) {
	m_Filter.Create(m_hWnd, rcDefault, nullptr, WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | ES_AUTOHSCROLL, 0, IDC_FILTER);
	m_Filter.SetWatermark(L"Filter (Ctrl+L)");
	m_Tree.Create(m_hWnd, rcDefault, nullptr,
		WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_BORDER | TVS_HASBUTTONS | TVS_LINESATROOT | TVS_SHOWSELALWAYS | TVS_FULLROWSELECT,
		0, IDC_TREE);
	m_Tree.SetExtendedStyle(TVS_EX_DOUBLEBUFFER, TVS_EX_DOUBLEBUFFER);
	return 0;
}

LRESULT CIndexPane::OnSize(UINT, WPARAM, LPARAM, BOOL&) {
	Layout();
	return 0;
}

LRESULT CIndexPane::OnEraseBkgnd(UINT, WPARAM wParam, LPARAM, BOOL&) {
	CRect rc;
	GetClientRect(&rc);
	::FillRect((HDC)wParam, &rc, ::GetSysColorBrush(COLOR_WINDOW));
	return 1;
}

LRESULT CIndexPane::OnSetFocus(UINT, WPARAM, LPARAM, BOOL&) {
	m_Tree.SetFocus();
	return 0;
}

ManEntry const* CIndexPane::EntryOf(HTREEITEM hItem) const {
	if (!hItem)
		return nullptr;
	auto data = (LPARAM)m_Tree.GetItemData(hItem);
	return data >= 0 ? &m_Entries[data] : nullptr;
}

HTREEITEM CIndexPane::EntryItemAt(POINT screen) const {
	m_Tree.ScreenToClient(&screen);
	UINT flags = 0;
	auto hItem = m_Tree.HitTest(screen, &flags);
	return hItem && (flags & TVHT_ONITEM) && EntryOf(hItem) ? hItem : nullptr;
}

// the tree's menu (it sends WM_CONTEXTMENU to its parent): from the mouse, for the entry clicked; from the keyboard
// (Shift+F10, the menu key), for the one selected
LRESULT CIndexPane::OnContextMenu(UINT, WPARAM wParam, LPARAM lParam, BOOL& bHandled) {
	if ((HWND)wParam != m_Tree) {
		bHandled = FALSE;
		return 0;
	}
	CPoint pt(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
	HTREEITEM hItem;
	if (pt.x == -1 && pt.y == -1) {
		hItem = m_Tree.GetSelectedItem();
		CRect rc;
		if (!hItem || !m_Tree.GetItemRect(hItem, &rc, TRUE))
			return 0;
		pt.SetPoint(rc.left, rc.bottom);
		m_Tree.ClientToScreen(&pt);
	}
	else
		hItem = EntryItemAt(pt);
	auto entry = EntryOf(hItem);
	if (!entry)
		return 0;

	CMenu menu;
	menu.CreatePopupMenu();
	menu.AppendMenu(MF_STRING, ID_INDEX_OPEN, L"&Open");
	menu.AppendMenu(MF_STRING, ID_INDEX_OPENNEWTAB, L"Open in New &Tab\tCtrl+Click");
	menu.SetMenuDefaultItem(ID_INDEX_OPEN);
	m_Tree.SetItemState(hItem, TVIS_DROPHILITED, TVIS_DROPHILITED);     // the entry the menu is for
	auto cmd = m_Host.TrackMenu(menu, pt);
	m_Tree.SetItemState(hItem, 0, TVIS_DROPHILITED);
	switch (cmd) {
		case ID_INDEX_OPEN:
			m_Tree.SelectItem(hItem);       // notifies: the page is shown
			break;
		case ID_INDEX_OPENNEWTAB:
			m_Host.OnIndexOpenInNewTab(*entry);
			break;
	}
	return 0;
}

void CIndexPane::Layout() {
	if (!m_Filter)
		return;
	CRect rc;
	GetClientRect(&rc);
	auto dpi = DpiHelper::GetDpi(m_hWnd);
	// the edit's height: its font's, plus room for the border and a little padding
	CClientDC dc(m_Filter);
	auto old = dc.SelectFont(m_Filter.GetFont());
	TEXTMETRIC tm;
	dc.GetTextMetrics(&tm);
	dc.SelectFont(old);
	int height = tm.tmHeight + DpiHelper::Scale(8, dpi);
	int gap = DpiHelper::Scale(4, dpi);
	m_Filter.SetWindowPos(nullptr, 0, 0, rc.Width(), height, SWP_NOZORDER | SWP_NOACTIVATE);
	m_Tree.SetWindowPos(nullptr, 0, height + gap, rc.Width(), std::max(0, rc.Height() - height - gap), SWP_NOZORDER | SWP_NOACTIVATE);
}

void CIndexPane::SetImages(HIMAGELIST images) {
	m_Tree.SetImageList(images, TVSIL_NORMAL);
	m_Images.Destroy();
	m_Images.Attach(images);
}

void CIndexPane::SetFont(HFONT hFont) {
	m_Filter.SetFont(hFont);
	m_Tree.SetFont(hFont);
	Layout();
}

void CIndexPane::SetEntries(std::vector<ManEntry> entries) {
	std::sort(entries.begin(), entries.end(), [](auto const& a, auto const& b) {
		WCHAR ca = a.Section.empty() ? L'?' : a.Section[0], cb = b.Section.empty() ? L'?' : b.Section[0];
		if (ca != cb)
			return ChapterOrder(ca) < ChapterOrder(cb);
		int c = ::_wcsicmp(a.Name.c_str(), b.Name.c_str());
		if (c == 0)
			c = a.Name.compare(b.Name);
		if (c == 0)
			c = a.Section.compare(b.Section);
		return c < 0;
		});
	m_Entries = std::move(entries);
	m_Lower.clear();
	m_Lower.reserve(m_Entries.size());
	m_Groups.clear();
	for (int i = 0; i < (int)m_Entries.size(); i++) {
		auto const& e = m_Entries[i];
		m_Lower.push_back(ToLower(e.Name));
		WCHAR chapter = e.Section.empty() ? L'?' : e.Section[0];
		if (m_Groups.empty() || m_Groups.back().Chapter != chapter)
			m_Groups.push_back({ chapter });
		m_Groups.back().All.push_back(i);
	}
	ApplyFilter();
}

void CIndexPane::ApplyFilter() {
	auto filter = ToLower(m_FilterText);
	for (auto& g : m_Groups) {
		g.Shown.clear();
		for (int i : g.All)
			if (filter.empty() || m_Lower[i].find(filter) != std::wstring::npos)
				g.Shown.push_back(i);
	}
	BuildTree();
}

void CIndexPane::BuildTree() {
	m_Selecting = true;
	m_Tree.SetRedraw(FALSE);
	m_Tree.DeleteAllItems();
	size_t shown = 0;
	for (size_t i = 0; i < m_Groups.size(); i++) {
		auto& g = m_Groups[i];
		g.Item = nullptr;
		g.Populated = false;
		if (g.Shown.empty())
			continue;
		shown += g.Shown.size();
		CString text;
		text.Format(L"%s  (%zu)", (PCWSTR)SectionTitle(g.Chapter), g.Shown.size());
		TVINSERTSTRUCT tvis{};
		tvis.hParent = TVI_ROOT;
		tvis.hInsertAfter = TVI_LAST;
		tvis.item.mask = TVIF_TEXT | TVIF_PARAM | TVIF_CHILDREN | TVIF_IMAGE | TVIF_SELECTEDIMAGE;
		tvis.item.pszText = const_cast<PWSTR>((PCWSTR)text);
		tvis.item.lParam = GroupData(i);
		tvis.item.cChildren = 1;
		int image = SectionIcons::Image(g.Chapter);
		tvis.item.iImage = tvis.item.iSelectedImage = image < 0 ? SectionIcons::TreeNone : image;
		g.Item = m_Tree.InsertItem(&tvis);
	}
	// a short list of matches is shown open
	if (!m_FilterText.empty() && shown <= 400) {
		for (auto& g : m_Groups)
			if (g.Item) {
				Populate(g);
				m_Tree.Expand(g.Item, TVE_EXPAND);
			}
	}
	m_Tree.SetRedraw(TRUE);
	m_Tree.Invalidate();
	m_Selecting = false;
}

void CIndexPane::Populate(Group& g) {
	if (g.Populated || !g.Item)
		return;
	g.Populated = true;
	m_Tree.SetRedraw(FALSE);
	TVINSERTSTRUCT tvis{};
	tvis.hParent = g.Item;
	tvis.hInsertAfter = TVI_LAST;
	tvis.item.mask = TVIF_TEXT | TVIF_PARAM | TVIF_IMAGE | TVIF_SELECTEDIMAGE;
	std::wstring text;
	for (int i : g.Shown) {
		auto const& e = m_Entries[i];
		int image = SectionIcons::Image(e.Kind);      // (a name without a kind has none: its group has its section's)
		tvis.item.iImage = tvis.item.iSelectedImage = image < 0 ? SectionIcons::TreeNone : image;
		text = e.Name;
		if (e.Section.size() > 1)       // 3p, 1ssl, 2const: the section isn't just the chapter
			text += L" (" + e.Section + L")";
		tvis.item.pszText = text.data();
		tvis.item.lParam = i;
		m_Tree.InsertItem(&tvis);
	}
	m_Tree.SetRedraw(TRUE);
}

CIndexPane::Group* CIndexPane::FindGroup(WCHAR chapter) {
	for (auto& g : m_Groups)
		if (g.Chapter == chapter)
			return &g;
	return nullptr;
}

LRESULT CIndexPane::OnTreeItemExpanding(int, LPNMHDR hdr, BOOL&) {
	auto nm = reinterpret_cast<NMTREEVIEW*>(hdr);
	if (nm->action & TVE_EXPAND) {
		auto data = nm->itemNew.lParam;
		if (data < 0)
			Populate(m_Groups[-data - 1]);
	}
	return FALSE;
}

LRESULT CIndexPane::OnTreeSelChanged(int, LPNMHDR hdr, BOOL&) {
	if (m_Selecting)
		return 0;
	auto nm = reinterpret_cast<NMTREEVIEW*>(hdr);
	if (nm->itemNew.hItem && nm->itemNew.lParam >= 0)
		m_Host.OnIndexSelect(m_Entries[nm->itemNew.lParam]);
	return 0;
}

LRESULT CIndexPane::OnFilterChanged(WORD, WORD, HWND, BOOL&) {
	CString text;
	m_Filter.GetWindowText(text);
	text.Trim();
	if (m_FilterText == (PCWSTR)text)
		return 0;
	int page = GetSelectedPage();
	m_FilterText = text;
	ApplyFilter();
	// keep the page that was selected, if it's still listed
	if (page) {
		for (auto& g : m_Groups) {
			if (!g.Populated)
				continue;
			for (auto h = m_Tree.GetChildItem(g.Item); h; h = m_Tree.GetNextSiblingItem(h)) {
				if (m_Entries[m_Tree.GetItemData(h)].PageId == page) {
					m_Selecting = true;
					m_Tree.SelectItem(h);
					m_Selecting = false;
					return 0;
				}
			}
		}
	}
	return 0;
}

int CIndexPane::GetSelectedPage() const {
	auto h = m_Tree.GetSelectedItem();
	if (!h)
		return 0;
	auto data = (LPARAM)m_Tree.GetItemData(h);
	return data >= 0 ? m_Entries[data].PageId : 0;
}

void CIndexPane::SelectPage(int pageId) {
	if (GetSelectedPage() == pageId)
		return;
	// the page's own entry: the first one for it that isn't an alias
	int index = -1;
	for (int i = 0; i < (int)m_Entries.size(); i++) {
		if (m_Entries[i].PageId == pageId && (index < 0 || !m_Entries[i].IsAlias)) {
			index = i;
			if (!m_Entries[i].IsAlias)
				break;
		}
	}
	if (index < 0)
		return;
	auto const& e = m_Entries[index];
	auto group = FindGroup(e.Section.empty() ? L'?' : e.Section[0]);
	if (!group)
		return;
	if (std::find(group->Shown.begin(), group->Shown.end(), index) == group->Shown.end()) {
		// filtered out: show everything again
		m_Filter.SetWindowText(L"");
		m_FilterText.clear();
		ApplyFilter();
	}
	Populate(*group);
	for (auto h = m_Tree.GetChildItem(group->Item); h; h = m_Tree.GetNextSiblingItem(h)) {
		if ((int)m_Tree.GetItemData(h) == index) {
			m_Selecting = true;
			m_Tree.SelectItem(h);
			m_Tree.EnsureVisible(h);
			m_Selecting = false;
			break;
		}
	}
}

void CIndexPane::GetState(std::wstring& filter, std::wstring& expanded) const {
	filter = m_FilterText;
	expanded.clear();
	for (auto const& g : m_Groups)
		if (g.Item && (m_Tree.GetItemState(g.Item, TVIS_EXPANDED) & TVIS_EXPANDED))
			expanded += g.Chapter;
}

void CIndexPane::SetState(std::wstring const& filter, std::wstring const& expanded) {
	m_Filter.SetWindowText(filter.c_str());     // (its delayed notification finds the filter applied)
	m_FilterText = filter;
	ApplyFilter();
	m_Tree.SetRedraw(FALSE);
	for (auto& g : m_Groups) {
		if (!g.Item)
			continue;
		if (expanded.find(g.Chapter) != std::wstring::npos) {
			Populate(g);
			m_Tree.Expand(g.Item, TVE_EXPAND);
		}
		else
			m_Tree.Expand(g.Item, TVE_COLLAPSE);
	}
	if (auto first = m_Tree.GetRootItem())
		m_Tree.EnsureVisible(first);
	m_Tree.SetRedraw(TRUE);
	m_Tree.Invalidate();
}

void CIndexPane::FocusFilter() {
	m_Filter.SetFocus();
	m_Filter.SetSelAll();
}

bool CIndexPane::PreTranslateMessage(MSG* pMsg) {
	// a middle click or Ctrl+click on an entry, or Ctrl+Enter on the selected one: in a new tab
	if (pMsg->hwnd == m_Tree) {
		bool ctrlClick = (pMsg->message == WM_LBUTTONDOWN || pMsg->message == WM_LBUTTONDBLCLK) && (pMsg->wParam & MK_CONTROL);
		if (ctrlClick) {
			// the tree doesn't see the click: its selection (and the current tab) stays as it was
			CPoint pt(GET_X_LPARAM(pMsg->lParam), GET_Y_LPARAM(pMsg->lParam));
			m_Tree.ClientToScreen(&pt);
			if (auto entry = EntryOf(EntryItemAt(pt))) {
				if (pMsg->message == WM_LBUTTONDOWN)    // (the second click of a double click: no second tab)
					m_Host.OnIndexOpenInNewTab(*entry);
				return true;
			}
		}
		else if (pMsg->message == WM_MBUTTONUP) {
			CPoint pt(GET_X_LPARAM(pMsg->lParam), GET_Y_LPARAM(pMsg->lParam));
			m_Tree.ClientToScreen(&pt);
			if (auto entry = EntryOf(EntryItemAt(pt))) {
				m_Host.OnIndexOpenInNewTab(*entry);
				return true;
			}
		}
		else if (pMsg->message == WM_KEYDOWN && pMsg->wParam == VK_RETURN && ::GetKeyState(VK_CONTROL) < 0) {
			if (auto entry = EntryOf(m_Tree.GetSelectedItem()))
				m_Host.OnIndexOpenInNewTab(*entry);
			return true;
		}
	}
	// Enter or Down in the filter box: on to the first match
	if (pMsg->hwnd == m_Filter && pMsg->message == WM_KEYDOWN && (pMsg->wParam == VK_RETURN || pMsg->wParam == VK_DOWN)) {
		// the delayed filter, now
		BOOL handled;
		OnFilterChanged(0, 0, nullptr, handled);
		for (auto& g : m_Groups) {
			if (!g.Item)
				continue;
			Populate(g);
			if (auto h = m_Tree.GetChildItem(g.Item)) {
				m_Tree.Expand(g.Item, TVE_EXPAND);
				m_Tree.SelectItem(h);      // notifies: the page is shown
				m_Tree.EnsureVisible(h);
				break;
			}
		}
		m_Tree.SetFocus();
		return true;
	}
	return false;
}
