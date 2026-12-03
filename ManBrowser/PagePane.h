#pragma once

#include <QuickFindEdit.h>
#include <MarkdownView.h>
#include "resource.h"

struct ManPage;
class CPagePane;

// what a page pane tells its owner
struct IPageHost {
	virtual bool OnLinkClick(CPagePane& pane, PCWSTR url, bool newTab) = 0;    // true: handled
	virtual void OnHotLink(PCWSTR url) = 0;         // null: the mouse left the link
	virtual UINT TrackMenu(HMENU hMenu, POINT pt) = 0;  // the command picked (0: none)
};

// A tab of the right pane: a find box and a list of the page's sections over the Markdown view of a page. Typing finds as you type and shades every
// match. Each tab has its own history (Back, Forward). Made with new: the window deletes it when it's destroyed
// (the tab view destroys it when its tab is closed).
class CPagePane : public CWindowImpl<CPagePane> {
public:
	DECLARE_WND_CLASS_EX(L"ManBrowserPagePane", CS_HREDRAW | CS_VREDRAW, -1)

	explicit CPagePane(IPageHost& host) : m_Host(host) {}

	void ShowPage(ManPage const& page);
	void ShowText(PCWSTR markdown);
	void FindNext(bool up);
	void FocusFind();
	// and finds it from the top; the flags (MDVFF_WHOLEWORD, MDVFF_MATCHCASE) hold until the text is changed
	void SetFindText(PCWSTR text, int flags = 0);
	int MatchCount() const {
		return m_MatchCount;
	}
	void FocusSections();               // the list of sections, dropped down
	void SetFont(HFONT hFont);
	bool PreTranslateMessage(MSG* pMsg);
	CMarkdownViewCtrl& View() {
		return m_View;
	}

	// what the tab shows: a page (PageId), the results of a search (Query) or the start page (neither); and the tab's
	// history. Kept by the frame.
	struct Entry {
		int PageId{ 0 };
		std::wstring Query;
		int SearchFlags{ 0 };   // SearchFlags, of a search
		bool operator==(Entry const&) const = default;
	};
	int PageId{ 0 };
	std::wstring Query;
	int SearchFlags{ 0 };
	std::vector<Entry> History;
	int HistoryPos{ -1 };
	std::wstring Status;        // the status bar's text for the page

	BEGIN_MSG_MAP(CPagePane)
		MESSAGE_HANDLER(WM_CREATE, OnCreate)
		MESSAGE_HANDLER(WM_SIZE, OnSize)
		MESSAGE_HANDLER(WM_ERASEBKGND, OnEraseBkgnd)
		MESSAGE_HANDLER(WM_SETFOCUS, OnSetFocus)
		MESSAGE_HANDLER(WM_PAINT, OnPaint)
		MESSAGE_HANDLER(WM_FORWARDMSG, OnForwardMsg)
		COMMAND_HANDLER(IDC_FIND, EN_DELAYCHANGE, OnFindChanged)
		NOTIFY_HANDLER(IDC_VIEW, MDVN_LINKCLICK, OnLinkClick)
		NOTIFY_HANDLER(IDC_VIEW, MDVN_LINKHOT, OnLinkHot)
		NOTIFY_HANDLER(IDC_VIEW, MDVN_CONTEXTMENU, OnContextMenu)
		NOTIFY_HANDLER(IDC_VIEW, MDVN_SCROLLED, OnScrolled)
		COMMAND_HANDLER(IDC_SECTIONS, CBN_SELCHANGE, OnSectionChanged)
		COMMAND_HANDLER(IDC_SECTIONS, CBN_CLOSEUP, OnSectionsClosed)
	END_MSG_MAP()

private:
	void OnFinalMessage(HWND) override {
		delete this;
	}

	LRESULT OnCreate(UINT, WPARAM, LPARAM, BOOL&);
	LRESULT OnSize(UINT, WPARAM, LPARAM, BOOL&);
	LRESULT OnEraseBkgnd(UINT, WPARAM, LPARAM, BOOL&);
	LRESULT OnSetFocus(UINT, WPARAM, LPARAM, BOOL&);
	LRESULT OnPaint(UINT, WPARAM, LPARAM, BOOL&);
	LRESULT OnForwardMsg(UINT, WPARAM, LPARAM, BOOL&);
	LRESULT OnFindChanged(WORD, WORD, HWND, BOOL&);
	LRESULT OnLinkClick(int, LPNMHDR, BOOL&);
	LRESULT OnLinkHot(int, LPNMHDR, BOOL&);
	LRESULT OnContextMenu(int, LPNMHDR, BOOL&);
	LRESULT OnScrolled(int, LPNMHDR, BOOL&);
	LRESULT OnSectionChanged(WORD, WORD, HWND, BOOL&);
	LRESULT OnSectionsClosed(WORD, WORD, HWND, BOOL&);

	void Layout();
	void UpdateMatches();
	void FindFromTop();
	void FillSections();
	void SyncSection(int heading);
	CString FindText() const;

	IPageHost& m_Host;
	CQuickFindEdit m_Find;
	CString m_Matches;          // "12 matches", drawn beside the find box (a static's colors were the dialog's)
	CRect m_MatchesRect;
	int m_MatchCount{ 0 };
	int m_FindFlags{ 0 };       // SetFindText's, for its text
	CString m_FlagsText;
	CComboBox m_Sections;       // the page's headings (below the title); the item data is the heading's index
	CMarkdownViewCtrl m_View;
};
