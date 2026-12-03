#include "pch.h"
#include "SearchDlg.h"
#include "ManDatabase.h"

LRESULT CSearchDlg::OnInitDialog(UINT, WPARAM, LPARAM, BOOL&) {
	SetDialogIcon(IDI_FIND);
	CenterWindow(GetParent());
	SetDlgItemText(IDC_SEARCH, m_Query.c_str());
	CheckDlgButton(IDC_WHOLEWORDS, (m_Flags & SearchWholeWords) ? BST_CHECKED : BST_UNCHECKED);
	CheckDlgButton(IDC_IGNORECASE, (m_Flags & SearchIgnoreCase) ? BST_CHECKED : BST_UNCHECKED);
	GetDlgItem(IDOK).EnableWindow(!m_Query.empty());
	// the words, selected: typing replaces them
	CEdit edit(GetDlgItem(IDC_SEARCH));
	GotoDlgCtrl(edit);
	edit.SetSelAll();
	return FALSE;
}

LRESULT CSearchDlg::OnTextChanged(WORD, WORD, HWND, BOOL&) {
	GetDlgItem(IDOK).EnableWindow(GetDlgItem(IDC_SEARCH).GetWindowTextLength() > 0);
	return 0;
}

LRESULT CSearchDlg::OnOK(WORD, WORD, HWND, BOOL&) {
	CString text;
	GetDlgItemText(IDC_SEARCH, text);
	text.Trim();
	if (text.IsEmpty())
		return 0;
	m_Query = text;
	m_Flags = (IsDlgButtonChecked(IDC_WHOLEWORDS) ? SearchWholeWords : 0) | (IsDlgButtonChecked(IDC_IGNORECASE) ? SearchIgnoreCase : 0);
	EndDialog(IDOK);
	return 0;
}

LRESULT CSearchDlg::OnCancel(WORD, WORD, HWND, BOOL&) {
	EndDialog(IDCANCEL);
	return 0;
}
