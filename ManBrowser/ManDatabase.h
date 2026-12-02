#pragma once

// Read-only access to the database tools\build_mandb.py makes: the pages (Markdown), the aliases that name them,
// and lookups for the man:NAME(SECTION) links in the pages.

struct sqlite3;

struct ManEntry {           // a name in the index: a page, or an alias of one
	std::wstring Name;
	std::wstring Section;   // "2", "3p", "1ssl", ...
	int PageId;
	bool IsAlias;
};

struct ManPage {
	int Id{};
	std::wstring Name;
	std::wstring Section;
	std::wstring Summary;
	std::wstring Package;
	std::wstring Markdown;
};

class ManDatabase {
public:
	ManDatabase() = default;
	ManDatabase(ManDatabase const&) = delete;
	ManDatabase& operator=(ManDatabase const&) = delete;
	~ManDatabase();

	bool Open(PCWSTR path, std::wstring& error);
	void Close();
	bool IsOpen() const noexcept {
		return m_Db != nullptr;
	}
	std::wstring const& Path() const noexcept {
		return m_Path;
	}

	std::vector<ManEntry> LoadEntries() const;
	std::optional<ManPage> GetPage(int id) const;
	// the page a name(section) refers to, 0 if none: an exact match first (a page before an alias), then the name in
	// any case and a section that starts with the one given ("3" finds "3p"); an empty section finds the lowest
	int Resolve(std::wstring_view name, std::wstring_view section) const;
	std::wstring Meta(PCSTR key) const;

private:
	sqlite3* m_Db{ nullptr };
	std::wstring m_Path;
};

std::wstring Utf8ToWide(std::string_view text);
std::string WideToUtf8(std::wstring_view text);
