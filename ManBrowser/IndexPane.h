#pragma once

#include <QuickFindEdit.h>
#include "ManDatabase.h"
#include "resource.h"

// what the index pane tells its owner
struct IIndexHost {
	virtual void OnIndexSelect(ManEntry const& entry) = 0;            // in the current tab
	virtual void OnIndexOpenInNewTab(ManEntry const& entry) = 0;
	virtual UINT TrackMenu(HMENU hMenu, POINT pt) = 0;                // the command picked (0: none)
};

// The left pane: a filter box over a tree with a node per section (1 User Commands, 2 System Calls, ...) whose
// children are the pages and aliases in it. A section's children are inserted when it's first expanded.
class CIndexPane : public CWindowImpl<CIndexPane> {
public:
	DECLARE_WND_CLASS_EX(L"ManBrowserIndexPane", CS_HREDRAW | CS_VREDRAW, -1)

	explicit CIndexPane(IIndexHost& host) : m_Host(host) {}

	void SetEntries(std::vector<ManEntry> entries);
	// selects the page's own entry (not an alias), clearing the filter if it hides it; no notification
	void SelectPage(int pageId);
	int GetSelectedPage() const;
	void FocusFilter();
	// the filter and the sections open (their chapters, "23"), to be the same when the app starts again
	void GetState(std::wstring& filter, std::wstring& expanded) const;
	void SetState(std::wstring const& filter, std::wstring const& expanded);
	void SetFont(HFONT hFont);
	void SetImages(HIMAGELIST images);     // the sections' icons (SectionIcons), for the groups; the pane owns them
	bool PreTranslateMessage(MSG* pMsg);

	BEGIN_MSG_MAP(CIndexPane)
		MESSAGE_HANDLER(WM_CREATE, OnCreate)
		MESSAGE_HANDLER(WM_SIZE, OnSize)
		MESSAGE_HANDLER(WM_ERASEBKGND, OnEraseBkgnd)
		MESSAGE_HANDLER(WM_SETFOCUS, OnSetFocus)
		MESSAGE_HANDLER(WM_CONTEXTMENU, OnContextMenu)
		COMMAND_HANDLER(IDC_FILTER, EN_DELAYCHANGE, OnFilterChanged)
		NOTIFY_HANDLER(IDC_TREE, TVN_SELCHANGED, OnTreeSelChanged)
		NOTIFY_HANDLER(IDC_TREE, TVN_ITEMEXPANDING, OnTreeItemExpanding)
	END_MSG_MAP()

private:
	struct Group {
		WCHAR Chapter;              // '1'..'9', 'n', 'l', ...
		std::vector<int> All;       // indices into m_Entries, sorted by name
		std::vector<int> Shown;     // those the filter lets through
		HTREEITEM Item{ nullptr };
		bool Populated{ false };
	};

	LRESULT OnCreate(UINT, WPARAM, LPARAM, BOOL&);
	LRESULT OnSize(UINT, WPARAM, LPARAM, BOOL&);
	LRESULT OnEraseBkgnd(UINT, WPARAM, LPARAM, BOOL&);
	LRESULT OnSetFocus(UINT, WPARAM, LPARAM, BOOL&);
	LRESULT OnContextMenu(UINT, WPARAM, LPARAM, BOOL&);
	LRESULT OnFilterChanged(WORD, WORD, HWND, BOOL&);
	LRESULT OnTreeSelChanged(int, LPNMHDR, BOOL&);
	LRESULT OnTreeItemExpanding(int, LPNMHDR, BOOL&);

	void Layout();
	HTREEITEM EntryItemAt(POINT screen) const;      // an entry's item (not a section's) under the point
	ManEntry const* EntryOf(HTREEITEM hItem) const;
	void ApplyFilter();
	void BuildTree();
	void Populate(Group& group);
	Group* FindGroup(WCHAR chapter);
	static CString SectionTitle(WCHAR chapter);

	IIndexHost& m_Host;
	CQuickFindEdit m_Filter;
	CTreeViewCtrl m_Tree;
	CImageListManaged m_Images;
	std::vector<ManEntry> m_Entries;
	std::vector<std::wstring> m_Lower;      // the entries' names in lower case, for filtering
	std::vector<Group> m_Groups;
	std::wstring m_FilterText;
	bool m_Selecting{ false };              // a selection made by the program: no notification
};
