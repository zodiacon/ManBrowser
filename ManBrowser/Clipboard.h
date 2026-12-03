#pragma once

// text on the clipboard (CF_UNICODETEXT), for the window that owns it
inline bool CopyTextToClipboard(HWND hWnd, std::wstring_view text) {
	if (!::OpenClipboard(hWnd))
		return false;
	::EmptyClipboard();
	bool ok = false;
	if (auto hMem = ::GlobalAlloc(GMEM_MOVEABLE, (text.size() + 1) * sizeof(WCHAR))) {
		auto p = static_cast<PWSTR>(::GlobalLock(hMem));
		text.copy(p, text.size());
		p[text.size()] = 0;
		::GlobalUnlock(hMem);
		ok = ::SetClipboardData(CF_UNICODETEXT, hMem) != nullptr;
		if (!ok)
			::GlobalFree(hMem);
	}
	::CloseClipboard();
	return ok;
}
