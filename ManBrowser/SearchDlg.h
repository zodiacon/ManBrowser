#pragma once

#include <DialogHelper.h>
#include "resource.h"

// Edit > Search All Pages: the words to search for, and how they match (whole words, ignoring case). The last search is
// the next one's start.
class CSearchDlg :
	public CDialogImpl<CSearchDlg>,
	public CDialogHelper<CSearchDlg> {
public:
	enum { IDD = IDD_SEARCH };

	CSearchDlg(std::wstring query, int flags) : m_Query(std::move(query)), m_Flags(flags) {}

	std::wstring const& Query() const {
		return m_Query;
	}
	int Flags() const {         // SearchFlags
		return m_Flags;
	}

	BEGIN_MSG_MAP(CSearchDlg)
		MESSAGE_HANDLER(WM_INITDIALOG, OnInitDialog)
		COMMAND_HANDLER(IDC_SEARCH, EN_CHANGE, OnTextChanged)
		COMMAND_ID_HANDLER(IDOK, OnOK)
		COMMAND_ID_HANDLER(IDCANCEL, OnCancel)
		CHAIN_MSG_MAP(CDialogHelper<CSearchDlg>)
	END_MSG_MAP()

private:
	LRESULT OnInitDialog(UINT, WPARAM, LPARAM, BOOL&);
	LRESULT OnTextChanged(WORD, WORD, HWND, BOOL&);
	LRESULT OnOK(WORD, WORD, HWND, BOOL&);
	LRESULT OnCancel(WORD, WORD, HWND, BOOL&);

	std::wstring m_Query;
	int m_Flags;
};
