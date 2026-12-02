#pragma once

#include <DialogHelper.h>
#include "resource.h"

class ManDatabase;

// Help > About: the app's name, version and copyright, its page on GitHub, and the database that is open
class CAboutDlg :
	public CDialogImpl<CAboutDlg>,
	public CDialogHelper<CAboutDlg> {
public:
	enum { IDD = IDD_ABOUTBOX };

	explicit CAboutDlg(ManDatabase const& db) : m_Db(db) {}

	BEGIN_MSG_MAP(CAboutDlg)
		MESSAGE_HANDLER(WM_INITDIALOG, OnInitDialog)
		MESSAGE_HANDLER(WM_DPICHANGED, OnDpiChanged)
		MESSAGE_HANDLER(WM_DPI_UPDATED, OnDpiUpdated)
		NOTIFY_HANDLER(IDC_LINK, NM_CLICK, OnLinkClick)
		NOTIFY_HANDLER(IDC_LINK, NM_RETURN, OnLinkClick)
		COMMAND_ID_HANDLER(IDOK, OnCloseCmd)
		COMMAND_ID_HANDLER(IDCANCEL, OnCloseCmd)
		CHAIN_MSG_MAP(CDialogHelper<CAboutDlg>)
	END_MSG_MAP()

private:
	LRESULT OnInitDialog(UINT, WPARAM, LPARAM, BOOL&);
	enum : UINT { WM_DPI_UPDATED = WM_APP + 1 };

	LRESULT OnDpiChanged(UINT, WPARAM, LPARAM, BOOL&);
	LRESULT OnDpiUpdated(UINT, WPARAM, LPARAM, BOOL&);
	LRESULT OnCloseCmd(WORD, WORD id, HWND, BOOL&);
	LRESULT OnLinkClick(int, LPNMHDR, BOOL&);

	void UpdateDpiResources();

	ManDatabase const& m_Db;
	CFont m_TitleFont;
};
