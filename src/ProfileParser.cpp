#include "ProfileParser.h"
#include "ConfigFile.h"

#include <QTextStream>
#include <QRegularExpression>

#include <algorithm>
#include <iterator>

// Matches the first "<name> <number> <unit>" in a filter line and captures the number. The spaces around the number are optional, as in E-APO.
// name and unit are regular expressions, extraNumberChars is added to the characters allowed in the number.
static QRegularExpression parameterPattern(const QString& name, const QString& unit, const QString& extraNumberChars = {})
{
	return QRegularExpression(name + "\\s*([\\d.eE+\\-" + extraNumberChars + "]+)\\s*" + unit);
}

// Returns -1 if the text isn't a number
static double parseFrequency(QString text)
{
	text.remove(QChar::Nbsp); // Some locales separate the thousands with it

	// Room EQ Wizard separates the thousands with a dot, so E-APO reads a dot before exactly three final digits as such a separator
	static const QRegularExpression thousandsDot(R"(^([^.eE]+)\.(\d{3})$)");
	text.replace(thousandsDot, "\\1\\2");

	bool ok = false;
	const double frequency = text.toDouble(&ok);
	return ok ? frequency : -1.0;
}

std::expected<ProfileData, QString> ProfileParser::parseProfile(const QString& filePath)
{
	const auto contents = readConfigFile(filePath);
	if (!contents)
		return std::unexpected(contents.error());

	QTextStream in(*contents);
	in.setEncoding(QStringConverter::Utf8);

	ProfileData data;
	data.fileHash = configFileHash(*contents);
	QString line;
	bool hasEnabledUnsupportedFilter = false;

	while (in.readLineInto(&line))
	{
		line = line.trimmed();
		if (line.isEmpty())
			continue;

		auto filterResult = parseLine(line);
		if (!filterResult.has_value())
			return std::unexpected(filterResult.error());

		auto& filter = filterResult.value();
		
		// Enabled unsupported filters block editing (no-op lines like "Filter: ON None" don't)
		if (auto* unsupported = dynamic_cast<UnsupportedFilter*>(filter.get()))
		{
			if (unsupported->isEnabled() && !unsupported->isNoOp())
				hasEnabledUnsupportedFilter = true;
		}

		data.filters.push_back(std::move(filter));
	}

	if (hasEnabledUnsupportedFilter)
		return std::unexpected("Profile contains enabled unsupported filters. Please disable them in EQ APO GUI first.");

	return data;
}

std::expected<FilterUniquePtr, QString> ProfileParser::parseLine(const QString& line)
{
	QString trimmedLine = line.trimmed();
	bool isCommented = trimmedLine.startsWith("#");
	QString cleanLine = isCommented ? trimmedLine.mid(1).trimmed() : trimmedLine;

	// A commented line that doesn't parse as a known command is a plain comment; an active one is an error
	const auto errorOrComment = [&](QString&& message) -> std::expected<FilterUniquePtr, QString> {
		if (isCommented)
			return std::make_unique<CommentLine>(cleanLine);
		return std::unexpected(std::move(message));
	};

	if (const auto preamp = parsePreampLine(cleanLine); preamp.isPreampLine)
	{
		if (!preamp.gain.has_value())
			return errorOrComment("Failed to parse Preamp line: " + line);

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
			return errorOrComment("Malformed filter line: " + line);

		const bool enabled = !isCommented && header.captured(1) == "ON";
		const QString token = header.captured(2);

		if (token == "None") // placeholder lines written by some tools; E-APO creates no filter for them
			return std::make_unique<UnsupportedFilter>(cleanLine, enabled, /*noOp=*/true);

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
			return std::make_unique<UnsupportedFilter>(cleanLine, enabled); // unknown filter type - preserved; blocks editing while enabled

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
			return errorOrComment("No Fc in filter line: " + line);
		const double fc = parseFrequency(fcText);

		// Stored for every type, but E-APO uses it only for peaking filters and shelves
		const QString gainText = gainPattern.match(params).captured(1);
		if (gainText.isEmpty() && (type == BiquadType::Peaking || isShelf))
			return errorOrComment("No gain in filter line: " + line);
		const double gain = gainText.toDouble();

		// Width: Q, or bandwidth in octaves (except shelves), or slope in dB (shelves only) - later ones take precedence, as in E-APO
		WidthKind widthKind = WidthKind::Default;
		double width = 0.0;
		const auto useWidthIfGiven = [&](WidthKind kind, const QRegularExpression& pattern) {
			if (const auto match = pattern.match(params); match.hasMatch())
			{
				widthKind = kind;
				width = match.captured(1).toDouble();
			}
		};
		useWidthIfGiven(WidthKind::Q, qPattern);
		if (isShelf)
			useWidthIfGiven(WidthKind::SlopeDb, slopePattern);
		else
			useWidthIfGiven(WidthKind::BandwidthOct, bandwidthPattern);
		if (width == 0.0) // E-APO treats a Q or a slope of zero as not given
			widthKind = WidthKind::Default;

		if (widthKind == WidthKind::Default && (type == BiquadType::Peaking || type == BiquadType::AllPass))
			return errorOrComment("No Q or bandwidth in filter line: " + line);

		return std::make_unique<BiquadFilter>(type, mapping->centerFreq, fc, gain, widthKind, width, enabled);
	}

	if (isCommented)
		return std::make_unique<CommentLine>(cleanLine);

	// Unrecognized active command (GraphicEQ:, Convolution:, Device:, ...) - it would affect processing
	// without being represented here, so treat as enabled unsupported and let parseProfile refuse the profile
	return std::make_unique<UnsupportedFilter>(cleanLine, true);
}

ProfileParser::PreampLine ProfileParser::parsePreampLine(const QString& cleanLine)
{
	// E-APO matches the trimmed key "Preamp" exactly (case-sensitively, spaces before ':' allowed) and scans
	// the value as "<number> dB" where the "dB" suffix is not actually verified, so it is optional here too
	static const QRegularExpression rePreamp(R"(^Preamp\s*:\s*([-+0-9.eE,]+))");
	const auto match = rePreamp.match(cleanLine);
	if (!match.hasMatch())
		return {};

	QString gainString = match.captured(1);
	gainString.replace(',', '.'); // E-APO accepts comma as decimal mark

	bool ok = false;
	const double gain = gainString.toDouble(&ok);
	return { .isPreampLine = true, .gain = ok ? std::optional(gain) : std::nullopt };
}

std::expected<void, QString> ProfileParser::saveProfile(const QString& filePath, const std::vector<FilterUniquePtr>& filters)
{
	QByteArray contents;
	for (const auto& filter : filters)
	{
		// Add comment prefix if filter is disabled
		if (!filter->isEnabled())
			contents += "# ";

		contents += filter->toConfigLine().toUtf8() + "\r\n";
	}

	return saveConfigFile(filePath, contents);
}
