#include "pch.h"
#include "AboutDlg.h"
#include "ManDatabase.h"
#include <VersionResourceHelper.h>
#include <IconHelper.h>
#include <DpiHelper.h>

LRESULT CAboutDlg::OnInitDialog(UINT, WPARAM, LPARAM, BOOL&) {
	SetDialogIcon(IDR_MAINFRAME);
	CenterWindow(GetParent());

	VersionResourceHelper vh;
	SetDlgItemText(IDC_TITLE, vh.GetValue(L"ProductName"));
	SetDlgItemText(IDC_VERSION, L"Version " + vh.GetValue(L"ProductVersion"));
	SetDlgItemText(IDC_DESCRIPTION, vh.GetValue(L"FileDescription"));
	SetDlgItemText(IDC_COPYRIGHT, vh.GetValue(L"LegalCopyright"));

	if (m_Db.IsOpen()) {
		SetDlgItemText(IDC_DB_FILE, m_Db.Path().c_str());
		SetDlgItemText(IDC_DB_PAGES, (m_Db.Meta("pages") + L" pages, " + m_Db.Meta("aliases") + L" aliases").c_str());
		// 2026-11-30T23:14:20Z: 2026-11-30 23:14:20 UTC
		auto built = m_Db.Meta("created");
		if (built.size() == 20 && built[10] == L'T' && built[19] == L'Z')
			built = built.substr(0, 10) + L" " + built.substr(11, 8) + L" UTC";
		auto generator = m_Db.Meta("generator");
		if (!generator.empty())
			built += L" by " + generator;
		SetDlgItemText(IDC_DB_BUILT, built.c_str());
		auto os = m_Db.Meta("os");
		SetDlgItemText(IDC_DB_SOURCE, os.empty() ? L"(not recorded)" : os.c_str());
	}
	else {
		SetDlgItemText(IDC_DB_FILE, L"No database is open");
		for (UINT id : { IDC_DB_PAGES, IDC_DB_BUILT, IDC_DB_SOURCE })
			SetDlgItemText(id, L"");
	}

	UpdateDpiResources();
	// OK has the focus, not the link (the first control that takes it)
	GotoDlgCtrl(GetDlgItem(IDOK));
	return FALSE;
}

// the title's font and the big icon, in the sizes of the dialog's DPI
void CAboutDlg::UpdateDpiResources() {
	LOGFONT lf;
	CFontHandle(GetFont()).GetLogFont(&lf);
	lf.lfHeight = lf.lfHeight * 3 / 2;
	lf.lfWeight = FW_BOLD;
	CFont font;
	font.CreateFontIndirect(&lf);
	GetDlgItem(IDC_TITLE).SetFont(font);
	m_TitleFont.Attach(font.Detach());      // (the old one goes now that the static has the new one)

	CStatic icon(GetDlgItem(IDC_APPICON));
	CRect rc;
	icon.GetClientRect(&rc);
	icon.SetIcon(IconHelper::LoadCached(IDR_MAINFRAME, std::min(rc.Width(), rc.Height())));
}

LRESULT CAboutDlg::OnDpiChanged(UINT, WPARAM, LPARAM, BOOL& bHandled) {
	// the dialog manager scales the controls and the font, and CDialogHelper reloads the caption's icons; the title's
	// font and the big icon follow once that's done
	bHandled = FALSE;
	PostMessage(WM_DPI_UPDATED);
	return 0;
}

LRESULT CAboutDlg::OnDpiUpdated(UINT, WPARAM, LPARAM, BOOL&) {
	UpdateDpiResources();
	return 0;
}

LRESULT CAboutDlg::OnCloseCmd(WORD, WORD id, HWND, BOOL&) {
	EndDialog(id);
	return 0;
}

LRESULT CAboutDlg::OnLinkClick(int, LPNMHDR hdr, BOOL&) {
	auto link = reinterpret_cast<NMLINK*>(hdr);
	::ShellExecute(m_hWnd, L"open", link->item.szUrl, nullptr, nullptr, SW_SHOWNORMAL);
	return 0;
}
