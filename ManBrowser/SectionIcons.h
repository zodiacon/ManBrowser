#pragma once

#include "resource.h"

// The icons of sections 1 to 8 (Res\number-N.ico): the index's groups and the tabs of pages show them. The other
// sections (9, n, l) have none.
namespace SectionIcons {
	inline constexpr int Count = 8;
	// in a tree view, an index past the images (nothing is drawn; -1 would be I_IMAGECALLBACK)
	inline constexpr int TreeNone = Count;

	// an image list of the icons, size x size pixels (DpiHelper::SmallIconSize); the caller destroys it
	inline HIMAGELIST Create(int size) {
		CImageList images;
		images.Create(size, size, ILC_COLOR32 | ILC_MASK, Count, 0);
		for (int i = 0; i < Count; i++) {
			HICON hIcon = nullptr;
			::LoadIconWithScaleDown(ModuleHelper::GetResourceInstance(), MAKEINTRESOURCE(IDI_NUMBER1 + i), size, size, &hIcon);
			images.AddIcon(hIcon);
			if (hIcon)
				::DestroyIcon(hIcon);
		}
		return images.Detach();
	}

	// a chapter's image (its first character: 3 of 3p), -1 if it has none
	inline int Image(WCHAR chapter) {
		return chapter >= L'1' && chapter <= L'8' ? chapter - L'1' : -1;
	}

	inline int Image(std::wstring_view section) {
		return section.empty() ? -1 : Image(section[0]);
	}
}
