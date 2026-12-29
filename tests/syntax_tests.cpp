#include "testutils.h"

#include "Filter.h"
#include "ProfileParser.h"

#include <KSyntaxHighlighting/Definition>
#include <KSyntaxHighlighting/Format>
#include <KSyntaxHighlighting/Repository>
#include <KSyntaxHighlighting/SyntaxHighlighter>

#include <QStringList>
#include <QTextBlock>
#include <QTextDocument>

namespace {

// Returns the highlighting of a line as "Format<text>", without the parts in the default format
class LineHighlighter final : public KSyntaxHighlighting::SyntaxHighlighter {
public:
	LineHighlighter()
	{
		static const KSyntaxHighlighting::Repository repository;
		setDefinition(repository.definitionForName("Equalizer APO"));
		REQUIRE(definition().isValid());
		setDocument(&_document);
	}

	[[nodiscard]] QString highlighted(const QString& line)
	{
		_document.setPlainText(line);
		_parts.clear();
		rehighlight(); // At once: after setDocument(), text changes are highlighted from the event loop
		return _parts.join(' ');
	}

private:
	void applyFormat(int offset, int length, const KSyntaxHighlighting::Format& format) override
	{
		const QString text = currentBlock().text().mid(offset, length).trimmed();
		if (format.name() != "Normal Text" && !text.isEmpty())
			_parts << format.name() + '<' + text + '>';
	}

	QTextDocument _document;
	QStringList _parts;
};

// Whether E-APO applies the line, according to ProfileParser
[[nodiscard]] bool isActive(const ConfigFolder& folder, const QString& line)
{
	folder.write("line.txt", line.toUtf8());
	const auto profile = ProfileParser::parseProfile(folder.filePath("line.txt"));
	if (!profile)
		return true; // Refused, because it affects the sound in a way the app doesn't support

	const auto& filter = profile->filters.at(0);
	return filter->isEnabled() && !dynamic_cast<const TextLine*>(filter.get());
}

}

TEST_CASE("Syntax highlighting of E-APO configuration files", "[syntax]")
{
	LineHighlighter highlighter;
	const auto check = [&](const QString& line, const QString& expected) {
		CAPTURE(line);
		CHECK(highlighter.highlighted(line) == expected);
	};

	check("Preamp: -6.5 dB", "Command<Preamp:> Number<-6.5>");
	check("Filter 1: ON PK Fc 1000 Hz Gain -4 dB Q 1,41", "Command<Filter 1:> Filter Type<PK> Number<1000> Number<-4> Number<1,41>");
	check("Filter: ON LSC 12 dB Fc 80 Hz Gain 1e1 dB", "Command<Filter:> Filter Type<LSC> Number<12> Number<80> Number<1e1>");
	check("Filter: ON BP Fc100 Hz BW Oct 2", "Command<Filter:> Filter Type<BP> Number<100> Number<2>");
	check("Include: Music #2\\bass 1.txt", "Command<Include:> Text<Music #2\\bass 1.txt>"); // '#' starts a comment only at the start of a line
	check("Channel: L R 5", "Command<Channel:> Channel<L> Channel<R> Channel<5>");
	check("Copy: L=0.5*L+-6dB*VC1", "Command<Copy:> Channel<L> Operator<=> Number<0.5> Operator<*> Channel<L> Operator<+-> Number<6dB> Operator<*> Channel<VC1>");
	check("Copy: L=2+0.5+0 2=0.5*1", "Command<Copy:> Channel<L> Operator<=> Channel<2> Operator<+> Number<0.5> Operator<+> Number<0> Channel<2> Operator<=> Number<0.5> Operator<*> Channel<1>");
	check("GraphicEQ: 25 -3.4; 40 2", "Command<GraphicEQ:> Number<25> Number<-3.4> Number<40> Number<2>");
	check("Stage: post-mix Capture", "Command<Stage:> Constant<post-mix> Constant<Capture>");
	check("VSTPlugin: Library \"C:\\a b.dll\" Mix 0.5", "Command<VSTPlugin:> Text<\"C:\\a b.dll\"> Number<0.5>");
	check("If: sampleRate == 48000", "Condition<If:> Constant<sampleRate> Operator<==> Number<48000>");
	check("Else:", "Condition<Else:>");
	check("Include: `name + \"_a\"`.txt", "Command<Include:> Inline Expression Mark<`> Operator<+> Text<\"_a\"> Inline Expression Mark<`> Text<.txt>");
	check("Include: a\\`b.txt", "Command<Include:> Text<a> Inline Expression Mark<\\`> Text<b.txt>");

	check("Preamp: `a\\`5` dB", "Command<Preamp:> Inline Expression Mark<`> Inline Expression Mark<\\`> Number<5> Inline Expression Mark<`>");
	check("Device: `x`", "Command<Device:> Text<`x`>"); // No inline expressions here
	check("If: `5`", "Condition<If:> Number<5>");

	check("# Preamp: -6 dB", "Comment<# Preamp: -6 dB>");
	check("Filter 2: OFF PK Fc 50 Hz Gain 3 dB Q 1", "Comment<Filter 2: OFF PK Fc 50 Hz Gain 3 dB Q 1>");
	check("Equalizer: Generic", "");
}

TEST_CASE("Syntax highlighting and the profile parser agree on which lines E-APO applies", "[syntax]")
{
	const ConfigFolder folder;
	LineHighlighter highlighter;

	for (const QString command : { "Channel", "Convolution", "Copy", "Delay", "Device", "Else", "ElseIf", "EndIf", "Eval", "GraphicEQ", "If", "Include",
		"LoudnessCorrection", "Preamp", "Stage", "VSTPlugin", "Filter", "Filter 12", "Filters", "MyFilter", "Unknown", "" })
	{
		for (const QString key : { command, command.toLower(), "  \t" + command + " ", QChar{ QChar::Nbsp } + command, "x" + command, "#" + command, " # " + command })
		{
			for (const QString parameters : { ":", ": 5", ": ON PK Fc 100 Hz Gain 1 dB Q 1", ":ON\tHP Fc 100 Hz", ": ON XY", ": ON None", ": ON Nonesuch", ": ON", ": ONPK", ": on PK",
				": OFF PK Fc 100 Hz Gain 1 dB Q 1", ": OFF `x`", ": `x`", ": ON `x`", " 5" })
			{
				const QString line = key + parameters;
				const QString highlighted = highlighter.highlighted(line);
				CAPTURE(line, highlighted);
				CHECK(isActive(folder, line) == (highlighted.contains("Command<") || highlighted.contains("Condition<")));
			}
		}
	}
}
