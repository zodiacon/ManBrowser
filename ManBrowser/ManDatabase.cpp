#include "pch.h"
#include "ManDatabase.h"
#include <sqlite3.h>

std::wstring Utf8ToWide(std::string_view text) {
	if (text.empty())
		return {};
	int n = ::MultiByteToWideChar(CP_UTF8, 0, text.data(), (int)text.size(), nullptr, 0);
	std::wstring result(n, L'\0');
	::MultiByteToWideChar(CP_UTF8, 0, text.data(), (int)text.size(), result.data(), n);
	return result;
}

std::string WideToUtf8(std::wstring_view text) {
	if (text.empty())
		return {};
	int n = ::WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), nullptr, 0, nullptr, nullptr);
	std::string result(n, '\0');
	::WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), result.data(), n, nullptr, nullptr);
	return result;
}

namespace {
	// a prepared statement that finalizes itself
	class Statement {
	public:
		Statement(sqlite3* db, PCSTR sql) {
			if (sqlite3_prepare_v2(db, sql, -1, &m_Stmt, nullptr) != SQLITE_OK)
				m_Stmt = nullptr;
		}
		~Statement() {
			sqlite3_finalize(m_Stmt);
		}
		Statement(Statement const&) = delete;
		Statement& operator=(Statement const&) = delete;

		explicit operator bool() const noexcept {
			return m_Stmt != nullptr;
		}
		bool Step() {
			return m_Stmt && sqlite3_step(m_Stmt) == SQLITE_ROW;
		}
		void Bind(int index, std::string const& text) {
			sqlite3_bind_text(m_Stmt, index, text.c_str(), (int)text.size(), SQLITE_TRANSIENT);
		}
		void Bind(int index, int value) {
			sqlite3_bind_int(m_Stmt, index, value);
		}
		int Int(int column) const {
			return sqlite3_column_int(m_Stmt, column);
		}
		std::wstring Text(int column) const {
			auto text = reinterpret_cast<PCSTR>(sqlite3_column_text(m_Stmt, column));
			return text ? Utf8ToWide({ text, (size_t)sqlite3_column_bytes(m_Stmt, column) }) : std::wstring();
		}

	private:
		sqlite3_stmt* m_Stmt{ nullptr };
	};
}

//
// matching in the text of the pages (UTF-8) as FTS5 doesn't: in a given case, or anywhere in a word. A letter's case is
// ASCII's (the pages' words are); the bytes of other characters are word characters.
//
namespace {
	bool IsWordByte(unsigned char c) {
		return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c >= 0x80;
	}

	unsigned char Fold(unsigned char c, bool ignoreCase) {
		return ignoreCase && c >= 'A' && c <= 'Z' ? (unsigned char)(c + 32) : c;
	}

	// where the term is in the text at or after from (npos: not there). Whole words: no word character just before it,
	// nor just after it unless it ends with * (the words that start with it)
	size_t FindTerm(std::string_view text, std::string_view term, size_t from, int flags) {
		bool whole = flags & SearchWholeWords, ignoreCase = flags & SearchIgnoreCase;
		bool prefix = whole && term.size() > 1 && term.back() == '*';
		if (prefix || (!whole && term.size() > 1 && term.back() == '*'))
			term.remove_suffix(1);
		if (term.empty() || term.size() > text.size())
			return std::string_view::npos;
		auto first = Fold(term[0], ignoreCase);
		bool checkStart = whole && IsWordByte(term.front()), checkEnd = whole && !prefix && IsWordByte(term.back());
		for (size_t i = from, last = text.size() - term.size(); i <= last; i++) {
			if (Fold(text[i], ignoreCase) != first)
				continue;
			size_t k = 1;
			while (k < term.size() && Fold(text[i + k], ignoreCase) == Fold(term[k], ignoreCase))
				k++;
			if (k < term.size())
				continue;
			if (checkStart && i > 0 && IsWordByte(text[i - 1]))
				continue;
			if (checkEnd && i + term.size() < text.size() && IsWordByte(text[i + term.size()]))
				continue;
			return i;
		}
		return std::string_view::npos;
	}

	std::string_view TextArg(sqlite3_value* value) {
		auto text = reinterpret_cast<PCSTR>(sqlite3_value_text(value));
		return text ? std::string_view(text, (size_t)sqlite3_value_bytes(value)) : std::string_view();
	}

	std::vector<std::string_view> SplitTerms(std::string_view terms) {
		std::vector<std::string_view> list;
		for (size_t start = 0; start <= terms.size();) {
			auto end = terms.find('\x1f', start);
			if (end == std::string_view::npos)
				end = terms.size();
			if (end > start)
				list.push_back(terms.substr(start, end - start));
			start = end + 1;
		}
		return list;
	}

	// mb_find(text, term, flags): 1 if the text has the term
	void SqlFind(sqlite3_context* ctx, int, sqlite3_value** args) {
		auto pos = FindTerm(TextArg(args[0]), TextArg(args[1]), 0, sqlite3_value_int(args[2]));
		sqlite3_result_int(ctx, pos != std::string_view::npos);
	}

	// mb_snippet(text, terms, flags): the text around the first of the terms (separated by \x1f) it has, the terms in it
	// between \x01 and \x02, as FTS5's snippet() has them
	void SqlSnippet(sqlite3_context* ctx, int, sqlite3_value** args) {
		auto text = TextArg(args[0]);
		auto terms = SplitTerms(TextArg(args[1]));
		int flags = sqlite3_value_int(args[2]);
		size_t pos = std::string_view::npos;
		for (auto term : terms)
			pos = std::min(pos, FindTerm(text, term, 0, flags));
		if (pos == std::string_view::npos) {
			sqlite3_result_text(ctx, "", 0, SQLITE_STATIC);
			return;
		}
		// about 60 characters before it and 140 after, cut at spaces
		size_t start = pos > 60 ? pos - 60 : 0, end = std::min(text.size(), pos + 140);
		if (start > 0) {
			auto space = text.find_first_of(" \n", start);
			start = space != std::string_view::npos && space < pos ? space + 1 : start;
		}
		if (end < text.size()) {
			auto space = text.find_last_of(" \n", end);
			end = space != std::string_view::npos && space > pos ? space : end;
		}
		while (start > 0 && start < text.size() && ((unsigned char)text[start] & 0xC0) == 0x80)
			start--;
		while (end < text.size() && ((unsigned char)text[end] & 0xC0) == 0x80)
			end++;

		// the matches in it, in order and not overlapping
		std::vector<std::pair<size_t, size_t>> matches;
		for (auto term : terms) {
			size_t length = term.size() > 1 && term.back() == '*' ? term.size() - 1 : term.size();
			for (auto at = FindTerm(text, term, start, flags); at != std::string_view::npos && at + length <= end;
				at = FindTerm(text, term, at + length, flags))
				matches.emplace_back(at, at + length);
		}
		std::sort(matches.begin(), matches.end());
		std::string out = start > 0 ? "\xE2\x80\xA6" : "";
		size_t at = start;
		for (auto [from, to] : matches) {
			if (from < at)
				continue;
			out.append(text.substr(at, from - at));
			out += '\x01';
			out.append(text.substr(from, to - from));
			out += '\x02';
			at = to;
		}
		out.append(text.substr(at, end - at));
		if (end < text.size())
			out += "\xE2\x80\xA6";
		sqlite3_result_text(ctx, out.c_str(), (int)out.size(), SQLITE_TRANSIENT);
	}
}

ManDatabase::~ManDatabase() {
	Close();
}

bool ManDatabase::Open(PCWSTR path, std::wstring& error) {
	Close();
	sqlite3* db = nullptr;
	if (sqlite3_open_v2(WideToUtf8(path).c_str(), &db, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK) {
		error = db ? Utf8ToWide(sqlite3_errmsg(db)) : L"Out of memory";
		sqlite3_close(db);
		return false;
	}
	// a file SQLite can open is not necessarily one of ours
	Statement check(db, "SELECT count(*) FROM pages p JOIN names n ON n.page_id = p.id LIMIT 1");
	if (!check || !check.Step()) {
		error = L"Not a ManBrowser database (" + Utf8ToWide(sqlite3_errmsg(db)) + L").\nBuild one with tools\\build_mandb.py.";
		sqlite3_close(db);
		return false;
	}
	m_HasKind = (bool)Statement(db, "SELECT kind FROM names LIMIT 0");
	sqlite3_create_function_v2(db, "mb_find", 3, SQLITE_UTF8 | SQLITE_DETERMINISTIC, nullptr, SqlFind, nullptr, nullptr, nullptr);
	sqlite3_create_function_v2(db, "mb_snippet", 3, SQLITE_UTF8 | SQLITE_DETERMINISTIC, nullptr, SqlSnippet, nullptr, nullptr, nullptr);
	m_Db = db;
	m_Path = path;
	return true;
}

void ManDatabase::Close() {
	if (m_Db) {
		sqlite3_close(m_Db);
		m_Db = nullptr;
		m_Path.clear();
		m_HasKind = false;
	}
}

namespace {
	// the kind column's, else (NULL, or a database before kinds) the section's: commands in 1 and 8, file formats in 5,
	// games in 6, references in 7
	EntryKind ParseKind(std::wstring_view kind, std::wstring_view section) {
		static constexpr std::pair<std::wstring_view, EntryKind> kinds[] = {
			{ L"function", EntryKind::Function }, { L"macro", EntryKind::Macro }, { L"struct", EntryKind::Struct },
			{ L"enum", EntryKind::Enum }, { L"type", EntryKind::Type }, { L"constant", EntryKind::Constant },
			{ L"variable", EntryKind::Variable }, { L"unimplemented", EntryKind::Unimplemented }, { L"faq", EntryKind::Faq },
			{ L"license", EntryKind::License }, { L"charset", EntryKind::Charset }, { L"boot", EntryKind::Boot },
			{ L"crypto", EntryKind::Crypto }, { L"network", EntryKind::Network }, { L"language", EntryKind::Language },
			{ L"kernel", EntryKind::Kernel }, { L"reference", EntryKind::Reference },
		};
		for (auto const& [name, value] : kinds)
			if (kind == name)
				return value;
		switch (section.empty() ? L'\0' : section[0]) {
			case L'1':
			case L'8': return EntryKind::Command;
			case L'5': return EntryKind::FileFormat;
			case L'6': return EntryKind::Game;
			case L'7': return EntryKind::Reference;
		}
		return EntryKind::None;
	}
}

std::vector<ManEntry> ManDatabase::LoadEntries() const {
	std::vector<ManEntry> entries;
	Statement stmt(m_Db, m_HasKind ? "SELECT name, section, page_id, is_alias, kind FROM names"
		: "SELECT name, section, page_id, is_alias, NULL FROM names");
	while (stmt.Step())
		entries.push_back({ stmt.Text(0), stmt.Text(1), stmt.Int(2), stmt.Int(3) != 0, ParseKind(stmt.Text(4), stmt.Text(1)) });
	return entries;
}

std::optional<ManPage> ManDatabase::GetPage(int id) const {
	Statement stmt(m_Db, m_HasKind ? "SELECT name, section, summary, package, markdown, kind FROM pages WHERE id = ?1"
		: "SELECT name, section, summary, package, markdown, NULL FROM pages WHERE id = ?1");
	stmt.Bind(1, id);
	if (!stmt.Step())
		return {};
	ManPage page;
	page.Id = id;
	page.Name = stmt.Text(0);
	page.Section = stmt.Text(1);
	page.Summary = stmt.Text(2);
	page.Package = stmt.Text(3);
	page.Markdown = stmt.Text(4);
	page.Kind = ParseKind(stmt.Text(5), page.Section);
	return page;
}

int ManDatabase::Resolve(std::wstring_view name, std::wstring_view section) const {
	auto n = WideToUtf8(name);
	auto s = WideToUtf8(section);
	if (!s.empty()) {
		Statement exact(m_Db, "SELECT page_id FROM names WHERE name = ?1 AND section = ?2 ORDER BY is_alias LIMIT 1");
		exact.Bind(1, n);
		exact.Bind(2, s);
		if (exact.Step())
			return exact.Int(0);
	}
	Statement loose(m_Db,
		"SELECT page_id FROM names WHERE name = ?1 COLLATE NOCASE AND section LIKE ?2 || '%' "
		"ORDER BY name = ?1 DESC, is_alias, section LIMIT 1");
	loose.Bind(1, n);
	loose.Bind(2, s);
	return loose.Step() ? loose.Int(0) : 0;
}

std::vector<std::wstring> ManDatabase::QueryTerms(std::wstring_view query) {
	std::vector<std::wstring> terms;
	size_t i = 0;
	while (i < query.size()) {
		if (iswspace(query[i])) {
			i++;
			continue;
		}
		size_t end;
		if (query[i] == L'"') {
			end = query.find(L'"', i + 1);
			if (end == std::wstring_view::npos)
				end = query.size();
			auto phrase = query.substr(i + 1, end - i - 1);
			if (!phrase.empty())
				terms.emplace_back(phrase);
			i = end + 1;
		}
		else {
			end = i;
			while (end < query.size() && !iswspace(query[end]) && query[end] != L'"')
				end++;
			terms.emplace_back(query.substr(i, end - i));
			i = end;
		}
	}
	return terms;
}

namespace {
	// the query in FTS5's syntax: each term a string (so - : ( and the like are text, not operators), all of them required;
	// a trailing * is a prefix
	std::string ToFtsQuery(std::vector<std::wstring> const& terms) {
		std::wstring fts;
		for (auto term : terms) {
			bool prefix = term.size() > 1 && term.back() == L'*';
			if (prefix)
				term.pop_back();
			std::wstring quoted = L"\"";
			for (auto c : term) {
				if (c == L'"')
					quoted += L'"';
				quoted += c;
			}
			quoted += L'"';
			if (prefix)
				quoted += L'*';
			if (!fts.empty())
				fts += L' ';
			fts += quoted;
		}
		return WideToUtf8(fts);
	}
}

SearchResults ManDatabase::Search(std::wstring_view query, int flags, int limit) const {
	SearchResults results;
	auto terms = QueryTerms(query);
	if (terms.empty())
		return results;
	bool whole = flags & SearchWholeWords, ignoreCase = flags & SearchIgnoreCase;
	auto first = terms[0];
	if (first.size() > 1 && first.back() == L'*')
		first.pop_back();

	// parameters: ?1 the FTS5 query, ?2 the first term, ?3 the limit, ?4 the flags, ?5 the terms (for the snippets),
	// ?6... each term
	std::string joined;
	for (auto const& term : terms) {
		if (!joined.empty())
			joined += '\x1f';
		joined += WideToUtf8(term);
	}
	// every term in the name, the summary or the text: with the index (whole words) only in a given case
	std::string filter;
	if (!(whole && ignoreCase)) {
		for (size_t i = 0; i < terms.size(); i++) {
			auto n = std::to_string(6 + i);
			filter += (filter.empty() ? "" : " AND ") + std::string("(mb_find(p.name, ?") + n + ", ?4) OR mb_find(p.summary, ?" + n +
				", ?4) OR mb_find(p.markdown, ?" + n + ", ?4))";
		}
	}
	std::string from, where, order, snippet;
	if (whole) {
		from = "pages_fts JOIN pages p ON p.id = pages_fts.rowid";
		where = "pages_fts MATCH ?1" + (filter.empty() ? "" : " AND " + filter);
		// the columns' weights: a word in the name counts most, then in the summary
		order = "p.name = ?2 COLLATE NOCASE DESC, bm25(pages_fts, 10.0, 4.0, 1.0)";
		snippet = ignoreCase ? "snippet(pages_fts, 2, char(1), char(2), '\xE2\x80\xA6', 24)" : "mb_snippet(p.markdown, ?5, ?4)";
	}
	else {
		from = "pages p";
		where = filter;
		order = "p.name = ?2 COLLATE NOCASE DESC, mb_find(p.name, ?2, ?4) DESC, mb_find(p.summary, ?2, ?4) DESC, p.name";
		snippet = "mb_snippet(p.markdown, ?5, ?4)";
	}
	auto bind = [&](Statement& stmt) {
		stmt.Bind(1, ToFtsQuery(terms));
		stmt.Bind(2, WideToUtf8(first));
		stmt.Bind(3, limit);
		stmt.Bind(4, flags);
		stmt.Bind(5, joined);
		for (size_t i = 0; i < terms.size(); i++)
			stmt.Bind(6 + (int)i, WideToUtf8(terms[i]));
	};

	Statement count(m_Db, ("SELECT count(*) FROM " + from + " WHERE " + where).c_str());
	if (!count) {
		// an older database without the index, or an SQLite without FTS5
		results.Error = L"This database can't be searched (" + Utf8ToWide(sqlite3_errmsg(m_Db)) + L").";
		return results;
	}
	bind(count);
	if (!count.Step()) {
		results.Error = Utf8ToWide(sqlite3_errmsg(m_Db));
		return results;
	}
	results.Total = count.Int(0);

	Statement stmt(m_Db, ("SELECT p.id, p.name, p.section, p.summary, " + snippet + " FROM " + from + " WHERE " + where +
		" ORDER BY " + order + " LIMIT ?3").c_str());
	bind(stmt);
	while (stmt.Step())
		results.Hits.push_back({ stmt.Int(0), stmt.Text(1), stmt.Text(2), stmt.Text(3), stmt.Text(4) });
	return results;
}

std::wstring ManDatabase::Meta(PCSTR key) const {
	Statement stmt(m_Db, "SELECT value FROM meta WHERE key = ?1");
	stmt.Bind(1, std::string(key));
	return stmt.Step() ? stmt.Text(0) : std::wstring();
}
