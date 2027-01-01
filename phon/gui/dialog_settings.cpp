// Phonometrica — implementation of dialog_settings.hpp.
// Copyright (C) 2019-2027 Julien Eychenne. GPLv3 or later (see LICENSE).

#include <QStringList>
#include <phon/application/settings.hpp>
#include <phon/gui/dialog_settings.hpp>

namespace phonometrica {

namespace {

String to_string(const QString &s)
{
	auto bytes = s.toUtf8();
	return String(bytes.constData(), bytes.size());
}

QString to_qstring(const Variant &v)
{
	auto s = v.to<String>();
	return QString::fromUtf8(s.data(), qsizetype(s.size()));
}

String category(const QString &key) { return to_string(key.section('/', 0, 0)); }

String name(const QString &key) { return to_string(key.section('/', 1)); }

} // namespace

DialogSettings::~DialogSettings()
{
	if (m_modified) Settings::save();
}

QVariant DialogSettings::value(const QString &key, const QVariant &fallback) const
{
	try
	{
		auto v = Settings::get_value(category(key), name(key));
		if (v.is_null()) return fallback;
		if (v.is_bool()) return v.to<bool>();
		if (v.is_number()) return v.to<double>();
		if (v.is<String>()) return to_qstring(v);
		if (v.is<List>())
		{
			QStringList result;
			auto list = v.to<List>();
			for (intptr_t i = 1; i <= list.size(); i++)
				if (list.get(i).is<String>()) result.append(to_qstring(list.get(i)));
			return result;
		}
	}
	catch (std::exception &) { } // no settings, or a value written by a script
	return fallback;
}

bool DialogSettings::contains(const QString &key) const
{
	return !value(key).isNull();
}

void DialogSettings::setValue(const QString &key, const QVariant &value)
{
	Variant v;
	switch (value.typeId())
	{
		case QMetaType::Bool:
			v = Variant::make(value.toBool());
			break;
		case QMetaType::Int:
		case QMetaType::LongLong:
			v = Variant::make<int64_t>(value.toLongLong());
			break;
		case QMetaType::Double:
			v = Variant::make(value.toDouble());
			break;
		case QMetaType::QStringList:
		{
			List list;
			for (auto &s : value.toStringList()) list.append(Variant::make(to_string(s)));
			v = Variant::make(list);
			break;
		}
		default:
			v = Variant::make(to_string(value.toString()));
	}
	try
	{
		Settings::set_value(category(key), name(key), std::move(v));
		m_modified = true;
	}
	catch (std::exception &) { } // no settings, or a script replaced the category: the choice is not remembered
}

void DialogSettings::remove(const QString &key)
{
	try
	{
		Settings::remove_value(category(key), name(key));
		m_modified = true;
	}
	catch (std::exception &) { }
}

} // namespace phonometrica
