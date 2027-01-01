// Phonometrica — undo the transformation of a model variable (e.g. log(Duration)) to show results on the original
// scale.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#ifndef PHONOMETRICA_BACK_TRANSFORM_HPP
#define PHONOMETRICA_BACK_TRANSFORM_HPP

#include <memory>
#include <QRegularExpression>
#include <QString>
#include <phon/statistics/formula_engine.hpp>
#include <phon/statistics/model.hpp>

namespace phonometrica {

// The way back from a transformed variable to its original scale.
struct BackTransform
{
	std::shared_ptr<FormulaEngine> engine;
	QString name;        // the original variable, e.g. "Duration"
	QString unit;        // its unit, e.g. "ms"
	QString expression;  // e.g. "log(x)"

	explicit operator bool() const { return engine != nullptr; }

	double operator()(double y) const { return engine ? engine->inverse(y) : y; }

	// Whether the transformation is a logarithm: back-transformed means are then geometric means.
	bool isLog() const { return expression.contains(QLatin1String("log")); }
};

// The back-transformation of variable `name` with unit information `info`: from its recorded origin, or else from a
// unit of the form "log(ms)", "log10(Hz)", "sqrt(ms)"... Empty if the variable is not transformed or cannot be undone.
inline BackTransform backTransformFor(const stats::UnitInfo &info, const QString &name)
{
	auto qs = [](const String &s) { return QString::fromUtf8(s.data(), (int) s.size()); };
	BackTransform bt;
	QString expression, source = qs(info.source), source_unit = qs(info.source_unit);
	if (info.transformed())
		expression = qs(info.expression);
	else
	{
		static const QRegularExpression re(QStringLiteral("^(log|log10|log2|sqrt|exp)\\((.+)\\)$"));
		auto match = re.match(qs(info.unit));
		if (!match.hasMatch()) return bt;
		expression = match.captured(1) + QStringLiteral("(x)");
		source_unit = match.captured(2);
	}
	auto engine = std::make_shared<FormulaEngine>();
	try
	{
		engine->parse(expression.toStdString());
	}
	catch (...)
	{
		return bt;
	}
	if (!engine->invertible()) return bt;
	bt.engine = engine;
	bt.name = source.isEmpty() ? name : source;
	bt.unit = source_unit;
	bt.expression = expression;
	return bt;
}

} // namespace phonometrica

#endif // PHONOMETRICA_BACK_TRANSFORM_HPP
