/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2019-2026 Julien Eychenne                                                                             *
 *                                                                                                                     *
 * This program is free software: you can redistribute it and/or modify it under the terms of the GNU General Public   *
 * License as published by the Free Software Foundation, either version 3 of the License, or (at your option) any      *
 * later version.                                                                                                      *
 *                                                                                                                     *
 * This program is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied  *
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU General Public License for more       *
 * details.                                                                                                            *
 *                                                                                                                     *
 * You should have received a copy of the GNU General Public License along with this program. If not, see              *
 * <http://www.gnu.org/licenses/>.                                                                                     *
 *                                                                                                                     *
 * Created: 05/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: Undo the transformation of a model variable (e.g. log(Duration)) to show results on the original scale.   *
 *                                                                                                                     *
 **********************************************************************************************************************/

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
