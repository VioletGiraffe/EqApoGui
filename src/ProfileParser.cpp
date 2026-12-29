#include "ProfileParser.h"
#include "ConfigFile.h"

#include <QRegularExpression>
#include <QStringList>

#include <algorithm>
#include <iterator>
#include <utility>

// Matches the first "<name> <number> <unit>" in a filter line and captures the number. The spaces around the number are optional, as in E-APO.
// name and unit are regular expressions, extraNumberChars is added to the characters allowed in the number.
static QRegularExpression parameterPattern(const QString& name, const QString& unit, const QString& extraNumberChars = {})
{
	// Unicode: E-APO accepts a no-break space as a space
	return QRegularExpression(name + "\\s*([0-9.eE+\\-" + extraNumberChars + "]+)\\s*" + unit, QRegularExpression::UseUnicodePropertiesOption);
}

// E-APO reads some numbers with strtod() and some with scanf(). They differ in what an exponent without digits means, as in "5e".
enum class UnfinishedExponent { Ignored, Error };

// Like E-APO, reads the number at the start of the text and ignores the rest: "-3.0-" is -3. Empty if the text doesn't start with a number.
static std::optional<double> parseLeadingNumber(const QString& text, UnfinishedExponent unfinishedExponent)
{
	static const QRegularExpression number(R"(^[+-]?([0-9]+\.?[0-9]*|\.[0-9]+)([eE][+-]?[0-9]+)?)");
	const auto match = number.match(text);
	if (!match.hasMatch())
		return {};

	const bool exponentIsUnfinished = !match.hasCaptured(2) && text.sliced(match.capturedEnd()).startsWith('e', Qt::CaseInsensitive);
	if (exponentIsUnfinished && unfinishedExponent == UnfinishedExponent::Error)
		return {};

	return match.captured().toDouble();
}

// Returns -1 if the text isn't a number, like E-APO
static double parseFrequency(QString text)
{
	text.remove(QChar::Nbsp); // Some locales separate the thousands with it
	const auto number = parseLeadingNumber(text, UnfinishedExponent::Error);
	if (!number)
		return -1.0;

	// Room EQ Wizard separates the thousands with a dot, so E-APO takes a dot before the last three characters for such a separator
	const bool isInThousands = text.size() >= 5 && text[text.size() - 4] == '.' && !text.contains('e', Qt::CaseInsensitive);
	return isInThousands ? *number * 1000.0 : *number;
}

// Like E-APO: a line that isn't valid UTF-8 is read in the ANSI encoding of the system
static QString decodeLine(const QByteArray& line)
{
	const QString text = QString::fromUtf8(line);
	return text.contains(QChar::ReplacementCharacter) ? QString::fromLocal8Bit(line) : text;
}

// E-APO skips every line that isn't a command, and every filter that isn't ON
static bool isIgnoredByEapo(const QString& line)
{
	const qsizetype colon = line.indexOf(':');
	if (colon < 0)
		return true;

	const QString command = line.first(colon).trimmed();
	if (command.startsWith("Filter"))
	{
		// "ON None" is a placeholder that some tools write.
		// An inline expression (`...`) can produce any text, "ON" included.
		// Unicode: E-APO accepts a no-break space as a space.
		static const QRegularExpression reActiveFilter(R"(^ON\s+(?!None(?![A-Za-z]))[A-Za-z]|`)", QRegularExpression::UseUnicodePropertiesOption);
		const QString parameters = line.sliced(colon + 1).trimmed();
		return parameters.startsWith("OFF") || !reActiveFilter.match(parameters).hasMatch();
	}

	static const QStringList otherCommands = { "Channel", "Convolution", "Copy", "Delay", "Device", "Else", "ElseIf", "EndIf", "Eval",
		"GraphicEQ", "If", "Include", "LoudnessCorrection", "Preamp", "Stage", "VSTPlugin" };
	return !otherCommands.contains(command);
}

std::expected<ProfileData, QString> ProfileParser::parseProfile(const QString& filePath)
{
	auto contents = readConfigFile(filePath);
	if (!contents)
		return std::unexpected(contents.error());

	ProfileData data;
	data.fileHash = configFileHash(*contents);
	if (contents->isEmpty())
		return data;

	if (contents->endsWith('\n'))
		contents->chop(1);

	for (QByteArray& line : contents->split('\n'))
	{
		while (line.endsWith('\r'))
			line.chop(1);

		auto filter = parseLine(line);
		if (!filter)
			return std::unexpected(filter.error());

		(*filter)->loadedLine = { .text = line, .configLine = (*filter)->toConfigLine(), .enabled = (*filter)->isEnabled() };
		data.filters.push_back(std::move(*filter));
	}

	return data;
}

std::expected<FilterUniquePtr, QString> ProfileParser::parseLine(const QByteArray& rawLine)
{
	const QString line = decodeLine(rawLine).trimmed();
	if (rawLine.startsWith("\xEF\xBB\xBF")) // E-APO takes a byte order mark for a part of the command and doesn't recognize it
		return std::make_unique<TextLine>(line);

	const bool isCommented = line.startsWith("#");
	const QString cleanLine = isCommented ? line.mid(1).trimmed() : line;

	// A line that isn't a valid preamp or supported filter is kept as text, unless it can affect the sound: the curve would be wrong without it
	const auto errorOrText = [&](QString&& message) -> std::expected<FilterUniquePtr, QString> {
		if (isCommented || isIgnoredByEapo(cleanLine))
			return std::make_unique<TextLine>(line);
		return std::unexpected(std::move(message));
	};

	if (cleanLine.contains('`'))
		return errorOrText("Inline expressions are not supported, please disable this line in E-APO's Configuration Editor first: " + cleanLine.section(':', 0, 0));

	if (const auto preamp = parsePreampLine(cleanLine); preamp.isPreampLine)
	{
		if (!preamp.gain.has_value())
			return errorOrText("Failed to parse Preamp line: " + line);

		return std::make_unique<PreampFilter>(*preamp.gain, !isCommented);
	}

	// Filter lines: both "Filter:" and the numbered "Filter 1:" form.
	// Keywords and filter types are case-sensitive, as in E-APO.
	// One extension: OFF (which E-APO simply ignores) and a comment prefix both mean "disabled".
	if (cleanLine.startsWith("Filter"))
	{
		static const QRegularExpression reHeader(R"(^Filter\s*[0-9]*\s*:\s*(ON|OFF)\s+([A-Za-z]+))");
		const auto header = reHeader.match(cleanLine);
		if (!header.hasMatch())
			return errorOrText("Malformed filter line: " + line);

		const bool enabled = !isCommented && header.captured(1) == "ON";
		const QString token = header.captured(2);

		struct TokenMapping { const char* token; BiquadType type; bool centerFreq; };
		static constexpr TokenMapping tokenMap[] = {
			{ "PK", BiquadType::Peaking, false }, { "PEQ", BiquadType::Peaking, false }, { "Modal", BiquadType::Peaking, false },
			{ "LP", BiquadType::LowPass, false }, { "LPQ", BiquadType::LowPass, false },
			{ "HP", BiquadType::HighPass, false }, { "HPQ", BiquadType::HighPass, false },
			{ "BP", BiquadType::BandPass, false },
			{ "NO", BiquadType::Notch, false },
			{ "AP", BiquadType::AllPass, false },
			{ "LS", BiquadType::LowShelf, false }, { "LSC", BiquadType::LowShelf, true },
			{ "HS", BiquadType::HighShelf, false }, { "HSC", BiquadType::HighShelf, true },
		};
		const auto* mapping = std::find_if(std::begin(tokenMap), std::end(tokenMap),
			[&token](const TokenMapping& m) { return token == m.token; });
		if (mapping == std::end(tokenMap))
			return errorOrText("Unsupported filter type, please disable this line in E-APO's Configuration Editor first: " + line);

		const BiquadType type = mapping->type;
		const bool isShelf = type == BiquadType::LowShelf || type == BiquadType::HighShelf;

		QString params = cleanLine.mid(header.capturedEnd(2));
		params.replace(',', '.'); // E-APO accepts comma as decimal mark

		static const QRegularExpression frequencyPattern = parameterPattern("\\sFc", "H\\s*z", "\\x{00A0}"); // yes, E-APO really allows "H z"
		static const QRegularExpression gainPattern = parameterPattern("\\sGain", "dB");
		static const QRegularExpression qPattern = parameterPattern("\\sQ", "");
		static const QRegularExpression bandwidthPattern = parameterPattern("\\sBW\\s+Oct", "");
		static const QRegularExpression slopePattern = parameterPattern("^", "dB"); // The slope directly follows the filter type

		const QString fcText = frequencyPattern.match(params).captured(1);
		if (fcText.isEmpty())
			return errorOrText("No Fc in filter line: " + line);
		const double fc = parseFrequency(fcText);

		// Stored for every type, but E-APO uses it only for peaking filters and shelves
		const QString gainText = gainPattern.match(params).captured(1);
		if (gainText.isEmpty() && (type == BiquadType::Peaking || isShelf))
			return errorOrText("No gain in filter line: " + line);
		const double gain = parseLeadingNumber(gainText, UnfinishedExponent::Ignored).value_or(0.0);

		// Width: Q, or bandwidth in octaves (except shelves), or slope in dB (shelves only) - later ones take precedence, as in E-APO
		WidthKind widthKind = WidthKind::Default;
		double width = 0.0;
		const auto useWidthIfGiven = [&](WidthKind kind, const QRegularExpression& pattern) {
			if (const auto match = pattern.match(params); match.hasMatch())
			{
				widthKind = kind;
				width = parseLeadingNumber(match.captured(1), UnfinishedExponent::Ignored).value_or(0.0);
			}
		};
		useWidthIfGiven(WidthKind::Q, qPattern);
		if (isShelf)
			useWidthIfGiven(WidthKind::SlopeDb, slopePattern);
		else
			useWidthIfGiven(WidthKind::BandwidthOct, bandwidthPattern);
		if (width == 0.0) // E-APO treats zero as not given
		{
			if (type == BiquadType::Peaking || type == BiquadType::AllPass)
				return errorOrText("No Q or bandwidth in filter line: " + line);

			if (widthKind == WidthKind::BandwidthOct)
				width = BiquadFilter::defaultQ(type); // E-APO uses the number of its default Q as octaves then
			else
				widthKind = WidthKind::Default;
		}

		return std::make_unique<BiquadFilter>(type, mapping->centerFreq, fc, gain, widthKind, width, enabled);
	}

	// Only the name: a GraphicEQ line can have thousands of characters
	return errorOrText("Unsupported command, please disable it in E-APO's Configuration Editor first: " + cleanLine.section(':', 0, 0));
}

ProfileParser::PreampLine ProfileParser::parsePreampLine(const QString& cleanLine)
{
	// E-APO matches the trimmed key "Preamp" exactly (case-sensitively, spaces before ':' allowed) and scans
	// the value as "<number> dB" where the "dB" suffix is not actually verified, so it is optional here too
	static const QRegularExpression rePreamp(R"(^Preamp\s*:\s*([-+0-9.eE,]+))", QRegularExpression::UseUnicodePropertiesOption);
	const auto match = rePreamp.match(cleanLine);
	if (!match.hasMatch() || cleanLine.contains('`')) // An inline expression can change the number
		return {};

	QString gainString = match.captured(1);
	gainString.replace(',', '.'); // E-APO accepts comma as decimal mark

	return { .isPreampLine = true, .gain = parseLeadingNumber(gainString, UnfinishedExponent::Error) };
}

static QByteArray lineToSave(const IFilter& filter)
{
	const QString configLine = filter.toConfigLine();
	const auto& loadedLine = filter.loadedLine;
	if (!loadedLine || configLine != loadedLine->configLine)
		return (filter.isEnabled() ? "" : "# ") + configLine.toUtf8();

	QByteArray line = loadedLine->text;
	if (filter.isEnabled() == loadedLine->enabled)
		return line;

	if (!filter.isEnabled())
	{
		setLineCommented(line, true);
		return line;
	}

	// The line was commented out, OFF, or both
	if (decodeLine(line).trimmed().startsWith('#')) // Decoded, because there can be a no-break space before the '#'
		setLineCommented(line, false);

	const qsizetype parametersStart = line.indexOf(':') + 1;
	const QByteArray parameters = line.sliced(parametersStart).trimmed();
	if (parameters.startsWith("OFF"))
		line = line.first(parametersStart) + " ON" + parameters.sliced(3);
	return line;
}

std::expected<QByteArray, QString> ProfileParser::saveProfile(const QString& filePath, const std::vector<FilterUniquePtr>& filters)
{
	QByteArray contents;
	for (const auto& filter : filters)
		contents += lineToSave(*filter) + "\r\n";

	if (auto result = saveConfigFile(filePath, contents); !result)
		return std::unexpected(std::move(result.error()));

	return configFileHash(contents);
}
