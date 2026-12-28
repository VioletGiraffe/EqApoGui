#pragma once

#include <QByteArray>
#include <QString>

#include <expected>

// Writes a file in the E-APO config folder. The new contents replace the old file in one step, so a failed save leaves it as it was.
[[nodiscard]] std::expected<void, QString> saveConfigFile(const QString& filePath, const QByteArray& contents);
