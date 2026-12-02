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

// A tab of the right pane: a find box over the Markdown view of a page. Typing finds as you type and shades every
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
	void SetFont(HFONT hFont);
	bool PreTranslateMessage(MSG* pMsg);
	CMarkdownViewCtrl& View() {
		return m_View;
	}

	// the page shown (0: the start page) and the tab's history; kept by the frame
	int PageId{ 0 };
	std::vector<int> History;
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

	void Layout();
	void UpdateMatches();
	CString FindText() const;

	IPageHost& m_Host;
	CQuickFindEdit m_Find;
	CString m_Matches;          // "12 matches", drawn beside the find box (a static's colors were the dialog's)
	CRect m_MatchesRect;
	CMarkdownViewCtrl m_View;
};
