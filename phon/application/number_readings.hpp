// Phonometrica — the numbers written with digits in a text, and the ways each one may have been said, in words: every
// spelling of the CLDR rules of the language and of its regional variants (number_speller.hpp).
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).
//
// For "1936" in French: "mille neuf cent trente-six" (cardinal), "dix-neuf-cent trente-six" (year), "mille neuf cent
// trente-sixième" (ordinal); for "92", also "nonante-deux" (fr_BE, fr_CH); for "06", "zéro six" (digit by digit, for
// numbers written with a leading zero or five digits or more). Which one was said is for the audio to decide (the
// Transcriber scores them with whisper).
//
// A number is a run of decimal digits of any script, not preceded by a letter or a digit, with groups of three
// digits separated by '.', ',' or a space ("1 000", "1,000", "1.000"), an optional decimal part ("2,5", "2.5"), and
// the letters attached to it ("4e", "1st", "14h"). Several readings are given when the separators are ambiguous
// ("1.000": a thousand, or one point zero zero zero). Letters attached to a number are dropped (ordinals: "4e" ->
// "quatrième" is one of the readings) or kept as a separate word ("14h" -> "quatorze h").

#ifndef PHONOMETRICA_NUMBER_READINGS_HPP
#define PHONOMETRICA_NUMBER_READINGS_HPP

#include <string>
#include <string_view>
#include <vector>
#include <phon/application/number_speller.hpp>

namespace phonometrica {

// A number written with digits in a text.
struct WrittenNumber
{
	// Bytes of the number in the text: its digits, separators and the letters attached to it.
	size_t start = 0, end = 0;

	// Its readings in words, without duplicates. Empty if the rules cannot spell it out.
	std::vector<std::string> readings;
};

class NumberReadings final
{
public:
	// Readings in `language`, an ISO 639 code such as "fr" (as whisper gives it), and its regional variants.
	explicit NumberReadings(std::string_view language);

	// False if there are no rules for the language: find() then finds the numbers but gives them no readings.
	bool available() const { return !m_spellers.empty(); }

	// The numbers written with digits in `text`, in order.
	std::vector<WrittenNumber> find(std::string_view text) const;

	// The readings of one number as written, e.g. "1936", "4e", "2,5" (empty if it is not a number).
	std::vector<std::string> readings(std::string_view number) const;

private:
	std::vector<NumberSpeller> m_spellers;
};

} // namespace phonometrica

#endif // PHONOMETRICA_NUMBER_READINGS_HPP
