#pragma once

#include "resource.h"
#include "ManDatabase.h"

// The icons of sections 1 to 8 (Res\number-N.ico) and of the kinds of names (Res\function.ico, Macro.ico, struct.ico,
// enum.ico, constant.ico, unknown.ico for unimplemented system calls, help.ico for questions and answers, command.ico for
// sections 1 and 8, file.ico for section 5, Game.ico for section 6; license.ico, character.ico, boot.ico, key.ico, network.ico, language.ico,
// kernel.ico and reference.ico for what the pages of section 7 are about), in one image list: the index's groups show
// the sections', its names their kinds', and the tabs their page's kind's, else its section's. The other kinds
// (variables, the overviews of sections 2 and 3, the names of sections 4 and 9) have none.
namespace SectionIcons {
	inline constexpr int Sections = 8;
	// in the order of KindImage
	inline constexpr UINT KindIcons[] = {
		IDI_FUNCTION, IDI_STRUCT, IDI_ENUM, IDI_CONSTANT, IDI_MACRO, IDI_UNKNOWN, IDI_HELP, IDI_COMMAND, IDI_FILE,
		IDI_LICENSE, IDI_CHARACTER, IDI_BOOT, IDI_KEY, IDI_NETWORK, IDI_LANGUAGE, IDI_KERNEL, IDI_REFERENCE, IDI_GAME };
	enum KindImage {
		FunctionImage = Sections, StructImage, EnumImage, ConstantImage, MacroImage, UnknownImage, HelpImage,
		CommandImage, FileImage, LicenseImage, CharacterImage, BootImage, KeyImage, NetworkImage, LanguageImage,
		KernelImage, ReferenceImage, GameImage };
	static_assert(GameImage == Sections + _countof(KindIcons) - 1);
	inline constexpr int Count = Sections + _countof(KindIcons);
	// in a tree view, an index past the images (nothing is drawn; -1 would be I_IMAGECALLBACK)
	inline constexpr int TreeNone = Count;

	// an image list of the icons, size x size pixels (DpiHelper::SmallIconSize); the caller destroys it
	inline HIMAGELIST Create(int size) {
		CImageList images;
		images.Create(size, size, ILC_COLOR32 | ILC_MASK, Count, 0);
		for (int i = 0; i < Count; i++) {
			HICON hIcon = nullptr;
			UINT id = i < Sections ? IDI_NUMBER1 + i : KindIcons[i - Sections];
			::LoadIconWithScaleDown(ModuleHelper::GetResourceInstance(), MAKEINTRESOURCE(id), size, size, &hIcon);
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

	// a kind's image, -1 if it has none. Types other than structs (typedefs) share the struct's.
	inline int Image(EntryKind kind) {
		switch (kind) {
			case EntryKind::Function: return FunctionImage;
			case EntryKind::Macro: return MacroImage;
			case EntryKind::Struct:
			case EntryKind::Type: return StructImage;
			case EntryKind::Enum: return EnumImage;
			case EntryKind::Constant: return ConstantImage;
			case EntryKind::Unimplemented: return UnknownImage;
			case EntryKind::Faq: return HelpImage;
			case EntryKind::Command: return CommandImage;
			case EntryKind::FileFormat: return FileImage;
			case EntryKind::Game: return GameImage;
			case EntryKind::License: return LicenseImage;
			case EntryKind::Charset: return CharacterImage;
			case EntryKind::Boot: return BootImage;
			case EntryKind::Crypto: return KeyImage;
			case EntryKind::Network: return NetworkImage;
			case EntryKind::Language: return LanguageImage;
			case EntryKind::Kernel: return KernelImage;
			case EntryKind::Reference: return ReferenceImage;
		}
		return -1;
	}

	// a page's: its kind's, else its section's
	inline int Image(EntryKind kind, std::wstring_view section) {
		int image = Image(kind);
		return image >= 0 ? image : Image(section);
	}
}
