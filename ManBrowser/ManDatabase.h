#pragma once

// Read-only access to the database tools\build_mandb.py makes: the pages (Markdown), the aliases that name them,
// and lookups for the man:NAME(SECTION) links in the pages.

struct sqlite3;

// what a name of sections 2 and 3 is, what a page of section 7 is about, or a page of questions in any section (the
// database's kind column; build_mandb.py's entry_kind)
enum class EntryKind : uint8_t {
	None,           // another section, an overview, a module; or a database built before kinds
	Function,
	Macro,          // one that takes arguments (FD_SET, assert); the others are constants
	Struct,         // or a union
	Enum,
	Type,           // another typedef
	Constant,
	Variable,
	Unimplemented,  // a system call Linux doesn't have (unimplemented(2))
	Faq,            // questions and answers (gitfaq(7))
	Command,        // a name of sections 1 and 8 (from the section: not in the database)
	FileFormat,     // a name of section 5 (likewise)
	Game,           // a name of section 6 (likewise)
	// what a page of section 7 is about
	License,
	Charset,
	Boot,
	Crypto,         // OpenSSL's pages, keys and authentication
	Network,
	Language,       // languages and syntaxes
	Kernel,         // the kernel's and the C library's facilities
	Reference,      // the rest (and section 7 in a database before kinds)
};

struct ManEntry {           // a name in the index: a page, or an alias of one
	std::wstring Name;
	std::wstring Section;   // "2", "3p", "1ssl", ...
	int PageId;
	bool IsAlias;
	EntryKind Kind;
};

struct ManPage {
	int Id{};
	std::wstring Name;
	std::wstring Section;
	std::wstring Summary;
	std::wstring Package;
	std::wstring Markdown;
	EntryKind Kind{};       // the page's own name's
};

struct SearchHit {
	int PageId;
	std::wstring Name;
	std::wstring Section;
	std::wstring Summary;
	std::wstring Snippet;   // the page's text around the matches; a match is between SnippetMatchStart and SnippetMatchEnd
};

// how the words of a search match
enum SearchFlags : int {
	SearchWholeWords = 1,       // else anywhere in a word ("sig" finds "sigaction")
	SearchIgnoreCase = 2,
	SearchDefault = SearchWholeWords | SearchIgnoreCase,
};

struct SearchResults {
	std::vector<SearchHit> Hits;    // the best first
	int Total{ 0 };                 // all the pages that match (Hits may hold fewer)
	std::wstring Error;             // the search couldn't run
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

	// search of the pages (names, summaries and text): the words of the query must all be in a page; "a phrase" in quotes,
	// and (whole words) word* for the words that start with it. A page named as the first word comes first.
	// Whole words, ignoring case: the full-text index (FTS5), best first. Whole words in their case: the index, then
	// the pages that have them in that case. Not whole words: every page's text, those with a word in their name first.
	SearchResults Search(std::wstring_view query, int flags, int limit) const;
	static constexpr WCHAR SnippetMatchStart = L'\x01', SnippetMatchEnd = L'\x02';
	// the query's terms: words and "phrases" (quotes removed, * kept)
	static std::vector<std::wstring> QueryTerms(std::wstring_view query);

private:
	sqlite3* m_Db{ nullptr };
	std::wstring m_Path;
	bool m_HasKind{ false };    // the database has the kind column (build_mandb.py 1.1 and later)
};

std::wstring Utf8ToWide(std::string_view text);
std::string WideToUtf8(std::wstring_view text);
