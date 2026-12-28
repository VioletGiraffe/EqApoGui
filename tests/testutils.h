#pragma once

#include "compiler/compiler_warnings_control.h"

DISABLE_COMPILER_WARNINGS
#include "3rdparty/catch2/catch.hpp"
RESTORE_COMPILER_WARNINGS

#include <QByteArray>
#include <QFile>
#include <QString>
#include <QTemporaryDir>

#include <Windows.h>

#include <memory>
#include <string>

namespace Catch {
	template<> struct StringMaker<QByteArray> {
		static std::string convert(QByteArray text) { return '"' + text.replace("\r", "\\r").replace("\n", "\\n").toStdString() + '"'; }
	};
	template<> struct StringMaker<QString> {
		static std::string convert(const QString& text) { return StringMaker<QByteArray>::convert(text.toUtf8()); }
	};
}

// A temporary folder in place of E-APO's config folder
class ConfigFolder {
public:
	ConfigFolder() { REQUIRE(_folder.isValid()); }

	[[nodiscard]] QString path() const { return _folder.path(); }
	[[nodiscard]] QString filePath(const QString& fileName) const { return _folder.filePath(fileName); }

	void write(const QString& fileName, const QByteArray& contents) const
	{
		QFile file{ filePath(fileName) };
		REQUIRE(file.open(QFile::WriteOnly));
		REQUIRE(file.write(contents) == contents.size());
	}

	[[nodiscard]] QByteArray read(const QString& fileName) const
	{
		QFile file{ filePath(fileName) };
		REQUIRE(file.open(QFile::ReadOnly));
		return file.readAll();
	}

private:
	const QTemporaryDir _folder;
};

using FileHandle = std::unique_ptr<void, decltype(&::CloseHandle)>;

// While the returned handle is open, the file can be read but not replaced
[[nodiscard]] inline FileHandle openWithoutDeleteSharing(const QString& filePath)
{
	const HANDLE file = ::CreateFileW(reinterpret_cast<const wchar_t*>(filePath.utf16()), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
	REQUIRE(file != INVALID_HANDLE_VALUE);
	return { file, &::CloseHandle };
}
