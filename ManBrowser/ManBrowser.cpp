// ManBrowser.cpp: a browser for Linux man pages, kept as Markdown in a SQLite database (tools\build_mandb.py)

#include "pch.h"
#include "resource.h"
#include "MainFrm.h"
#include "AppSettings.h"
#include <WTLHelper.h>

CAppModule _Module;
AppSettings g_Settings;

// the arguments of the command line (not the program's path)
static std::vector<std::wstring> GetArgs() {
	std::vector<std::wstring> args;
	int count = 0;
	if (auto argv = ::CommandLineToArgvW(::GetCommandLineW(), &count)) {
		for (int i = 1; i < count; i++)
			args.emplace_back(argv[i]);
		::LocalFree(argv);
	}
	return args;
}

// ManBrowser running already: it opens the pages (and comes to the front). True if it did.
static bool SendToRunning(std::vector<std::wstring> const& args) {
	auto hWnd = ::FindWindow(CMainFrame::GetWndClassInfo().m_wc.lpszClassName, nullptr);
	if (!hWnd)
		return false;
	std::wstring text;
	for (auto const& arg : args)
		text += arg + L'\n';
	DWORD pid = 0;
	::GetWindowThreadProcessId(hWnd, &pid);
	::AllowSetForegroundWindow(pid);
	COPYDATASTRUCT cds{ CMainFrame::CopyDataArgs, DWORD(text.size() * sizeof(WCHAR)), text.data() };
	DWORD_PTR result = 0;
	return ::SendMessageTimeout(hWnd, WM_COPYDATA, 0, (LPARAM)&cds, SMTO_ABORTIFHUNG, 5000, &result) && result;
}

static int Run(int nCmdShow, std::vector<std::wstring> args) {
	CMessageLoop theLoop;
	_Module.AddMessageLoop(&theLoop);

	CMainFrame wndMain(std::move(args));
	if (wndMain.CreateEx() == nullptr) {
		ATLTRACE(L"Main window creation failed!\n");
		_Module.RemoveMessageLoop();
		return 0;
	}
	// the saved placement shows the window as it was (normal or maximized)
	if (!AppSettings::Get().LoadWindowPosition(wndMain, L"MainWindow"))
		wndMain.ShowWindow(nCmdShow);

	int nRet = theLoop.Run();
	_Module.RemoveMessageLoop();
	return nRet;
}

int WINAPI wWinMain(_In_ HINSTANCE hInstance, _In_opt_ HINSTANCE, _In_ LPWSTR, _In_ int nCmdShow) {
	HRESULT hr = ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
	ATLASSERT(SUCCEEDED(hr));

	AtlInitCommonControls(ICC_BAR_CLASSES | ICC_TREEVIEW_CLASSES | ICC_STANDARD_CLASSES | ICC_LINK_CLASS);

	// pages to open: by the ManBrowser that's running, if there's one
	auto args = GetArgs();
	if (!args.empty() && (args[0] == L"/?" || args[0] == L"-?" || args[0] == L"-h" || args[0] == L"--help")) {
		::MessageBox(nullptr, CMainFrame::Usage().c_str(), L"ManBrowser", MB_ICONINFORMATION);
		::CoUninitialize();
		return 0;
	}
	if (!args.empty() && SendToRunning(args)) {
		::CoUninitialize();
		return 0;
	}

	auto& settings = AppSettings::Get();
	settings.LoadFromKey(L"SOFTWARE\\ScorpioSoftware\\ManBrowser");

	hr = _Module.Init(nullptr, hInstance);
	ATLASSERT(SUCCEEDED(hr));

	WTLHelper::InitDarkMode(settings.DarkMode() ? DarkModeKind::Dark : DarkModeKind::Light);

	int nRet = Run(nCmdShow, std::move(args));
	settings.Save();

	_Module.Term();
	::CoUninitialize();
	return nRet;
}
