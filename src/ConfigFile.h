#pragma once

#include <QByteArray>
#include <QString>

#include <expected>

// Reads a whole file in the E-APO config folder.
[[nodiscard]] std::expected<QByteArray, QString> readConfigFile(const QString& filePath);

// For detecting that a file was changed outside the app since it was read
[[nodiscard]] QByteArray configFileHash(const QByteArray& contents);

// Comments the line out or uncomments it. Requires that the line isn't in the requested state yet.
void setLineCommented(QByteArray& line, bool commented);

// Writes a file in the E-APO config folder. The new contents replace the old file in one step, so a failed save leaves it as it was.
[[nodiscard]] std::expected<void, QString> saveConfigFile(const QString& filePath, const QByteArray& contents);
