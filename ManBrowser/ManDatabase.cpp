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
	m_Db = db;
	m_Path = path;
	return true;
}

void ManDatabase::Close() {
	if (m_Db) {
		sqlite3_close(m_Db);
		m_Db = nullptr;
		m_Path.clear();
	}
}

std::vector<ManEntry> ManDatabase::LoadEntries() const {
	std::vector<ManEntry> entries;
	Statement stmt(m_Db, "SELECT name, section, page_id, is_alias FROM names");
	while (stmt.Step())
		entries.push_back({ stmt.Text(0), stmt.Text(1), stmt.Int(2), stmt.Int(3) != 0 });
	return entries;
}

std::optional<ManPage> ManDatabase::GetPage(int id) const {
	Statement stmt(m_Db, "SELECT name, section, summary, package, markdown FROM pages WHERE id = ?1");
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

std::wstring ManDatabase::Meta(PCSTR key) const {
	Statement stmt(m_Db, "SELECT value FROM meta WHERE key = ?1");
	stmt.Bind(1, std::string(key));
	return stmt.Step() ? stmt.Text(0) : std::wstring();
}
