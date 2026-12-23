/***********************************************************************************************************************
 *                                                                                                                     *
 * Copyright (C) 2026 Julien Eychenne                                                                                  *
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
 * Created: 22/12/2026                                                                                                 *
 *                                                                                                                     *
 * Purpose: test of the agreement between two layers (layer_agreement.hpp): Cohen's kappa against R, pairing of the    *
 * events, measures, fields of a coding protocol, dialog (CompareLayersDialog), and concordance of the disagreements   *
 * built by the annotation view. Runs offscreen.                                                                       *
 *                                                                                                                     *
 * Usage: QT_QPA_PLATFORM=offscreen test_layer_agreement [image]                                                       *
 *                                                                                                                     *
 * With an argument, the dialog is also drawn to image-light.png and image-dark.png, in the themes of the application. *
 *                                                                                                                     *
 ***********************************************************************************************************************/

#include <clocale>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QPushButton>
#include <QSettings>
#include <QTableWidget>
#include <QTabWidget>
#include <QTimer>
#include <phon/runtime.hpp>
#include <phon/application/annotation.hpp>
#include <phon/application/conc/concordance.hpp>
#include <phon/application/conc/query.hpp>
#include <phon/application/layer_agreement.hpp>
#include <phon/application/project.hpp>
#include <phon/application/protocol.hpp>
#include <phon/application/settings.hpp>
#include <phon/gui/annotation_view.hpp>
#include <phon/gui/compare_layers_dialog.hpp>
#include <phon/gui/theme/theme.hpp>
#include <phon/utils/file_system.hpp>

using namespace phonometrica;

static int g_failures = 0;

static void check(bool condition, const std::string &what)
{
	std::printf("%-100s %s\n", what.c_str(), condition ? "ok" : "FAILED");
	if (!condition) g_failures++;
}

static bool near(double x, double y, double tolerance = 1e-10) { return std::abs(x - y) <= tolerance; }

// Two concatenated fields; the second one is optional. Case is ignored.
static const char *CODES = R"({
	"name": "Codes", "version": "1", "type": "coding_protocol", "separator": "",
	"fields": [
		{"name": "Vowel", "match_all": "[a-z]", "values": [{"match": "e", "text": "schwa"}, {"match": "[^e]", "text": "other"}]},
		{"name": "Realization", "match_all": "[0-2]?", "values": [{"match": "0", "text": "absent"}, {"match": "1", "text": "present"}, {"match": "", "text": ""}]}
	]
})";

struct Span { double start, end; const char *label; };

static Layer intervals(const char *name, const std::vector<Span> &spans)
{
	Layer layer(String(name), false);
	for (auto &s : spans) layer.events.append(Event{s.start, s.end, String(s.label)});
	return layer;
}

static Layer instants(const char *name, const std::vector<std::pair<double, const char *>> &points)
{
	Layer layer(String(name), true);
	for (auto &p : points) layer.events.append(Event{p.first, p.first, String(p.second)});
	return layer;
}

// One-second intervals with these labels.
static Layer sequence(const char *name, const std::vector<const char *> &labels)
{
	std::vector<Span> spans;
	for (auto *label : labels) spans.push_back({double(spans.size()), double(spans.size() + 1), label});
	return intervals(name, spans);
}

static LayerAgreement compare(const Layer &a, const Layer &b, const AgreementOptions &options = {})
{
	LayerPair pair{&a, &b, "test"};
	return compare_layers(std::span<const LayerPair>(&pair, 1), options);
}

static LayerAgreement compare(const Layer &a, const Layer &b, PairingRule rule)
{
	AgreementOptions options;
	options.pairing = rule;
	return compare(a, b, options);
}

// The pairs of events, as "0-0 1-2 ".
static std::string pairs(const LayerAgreement &a)
{
	std::string s;
	for (auto &e : a.events)
		if (e.paired()) s += std::to_string(e.first) + "-" + std::to_string(e.second) + " ";
	return s;
}

static stats::CohenKappa kappa(const std::vector<std::vector<int>> &table)
{
	std::vector<intptr_t> x, y;
	for (size_t i = 0; i < table.size(); i++)
		for (size_t j = 0; j < table[i].size(); j++)
			for (int k = 0; k < table[i][j]; k++) { x.push_back(intptr_t(i)); y.push_back(intptr_t(j)); }
	return stats::cohen_kappa(x, y, intptr_t(table.size()));
}

template<typename F>
static std::string error_of(F f)
{
	try { f(); } catch (std::exception &e) { return e.what(); }
	return std::string();
}

static bool contains(const std::string &s, const char *what) { return s.find(what) != std::string::npos; }

template<typename T>
static T *find(QWidget &w, const QString &text)
{
	for (auto *child : w.findChildren<T *>())
		if (child->text() == text) return child;
	return nullptr;
}

static void test_kappa()
{
	// Kappa and its standard error: vcd::Kappa() and psych::cohen.kappa() in R.
	auto k = kappa({{40, 5, 3}, {6, 30, 4}, {2, 7, 23}});
	check(k.n == 120 && near(k.agreement, 0.775) && near(k.kappa, 0.65736040609) && near(k.se, 0.05776607627), "kappa of a 3 x 3 table, as in R");
	k = kappa({{90, 4}, {5, 1}});
	check(near(k.expected, 0.896) && near(k.kappa, 0.1346153846) && near(k.se, 0.1621009408), "kappa when a label dominates, as in R");
	k = kappa({{20, 5, 3}, {0, 0, 0}, {4, 2, 16}});
	check(near(k.kappa, 0.5035460993) && near(k.se, 0.1005159109), "kappa with a label that one coder does not use, as in R");
	k = kappa({{10, 0}, {0, 5}});
	check(k.kappa == 1 && k.se == 0, "perfect agreement");
	k = kappa({{7, 0}, {0, 0}});
	check(k.agreement == 1 && std::isnan(k.kappa) && std::isnan(k.se), "a single label: kappa is undefined");
	k = kappa({{0, 4}, {0, 0}});
	check(k.agreement == 0 && k.kappa == 0, "one label per coder, always different: kappa is 0");
	k = kappa({{0, 0}, {0, 0}});
	check(k.n == 0 && std::isnan(k.agreement) && std::isnan(k.kappa), "no item: nothing is defined");
}

static void test_pairing()
{
	auto a = sequence("a", {"x", "", "y", " z ", "\t"});
	auto r = compare(a, a);
	check(r.count1 == 3 && r.paired == 3 && pairs(r) == "0-0 2-2 3-3 ", "empty labels are left out");
	check(r.labels.kappa.kappa == 1 && r.labels.has_kappa() && !r.labels.has_interval() && r.start.identical && r.end.identical,
	      "a layer agrees with itself");
	check(r.events[2].label1 == "z", "the white space around labels is ignored");

	// Overlap: more than half of the longer interval.
	auto whole = intervals("whole", {{1.1, 1.3, "a"}});
	auto halves = intervals("halves", {{1.1, 1.2, "a"}, {1.2, 1.3, "b"}});
	r = compare(whole, halves);
	check(r.paired == 0 && r.count1 == 1 && r.count2 == 2 && r.event_agreement == 0 && r.events.size() == 3, "two equal halves are not paired with the whole");
	auto uneven = intervals("uneven", {{1.1, 1.19, "a"}, {1.19, 1.3, "b"}});
	check(pairs(compare(whole, uneven)) == "0-1 " && near(compare(whole, uneven).event_agreement, 2.0 / 3), "the part longer than half is");

	// A corrected alignment: "s" is short and moved by 20 ms.
	auto before = intervals("aligner", {{0, 0.10, "a"}, {0.10, 0.13, "s"}, {0.13, 0.30, "o"}});
	auto after = intervals("corrected", {{0, 0.12, "a"}, {0.12, 0.15, "s"}, {0.15, 0.30, "o"}});
	r = compare(before, after, PairingRule::Overlap);
	check(pairs(r) == "0-0 2-2 " && r.pairing == PairingRule::Overlap, "by overlap, a short interval that moved is not paired");
	r = compare(before, after, PairingRule::Order);
	check(pairs(r) == "0-0 1-1 2-2 ", "by order, it is");
	r = compare(before, after);
	check(r.pairing == PairingRule::Order && r.paired == 3, "the automatic rule chooses the order when the labels are identical");
	check(near(r.start.median, 0.020) && near(r.start.median_absolute, 0.020) && near(r.start.within[0], 1.0 / 3) && r.start.within[1] == 1,
	      "differences between starts, 20 ms being within 20 ms");
	check(near(r.end.median, 0.020) && r.end.count == 3 && !r.end.identical, "and between ends");
	auto relabelled = intervals("relabelled", {{0, 0.12, "a"}, {0.12, 0.15, "z"}, {0.15, 0.30, "o"}});
	check(compare(before, relabelled).pairing == PairingRule::Overlap, "it chooses the overlap when a label differs");

	// Three tokens with the same label; each coder missed a different one.
	auto coder1 = intervals("1", {{1, 1.5, "a"}, {2, 2.5, "a"}, {3, 3.5, "a"}});
	auto coder2 = intervals("2", {{2, 2.5, "a"}, {3, 3.5, "a"}, {4, 4.5, "a"}});
	r = compare(coder1, coder2);
	check(r.pairing == PairingRule::Overlap && pairs(r) == "1-0 2-1 ", "identical labels are not paired by order against the overlap");
	auto far = intervals("far", {{11, 11.5, "a"}, {12, 12.5, "a"}, {13, 13.5, "a"}});
	check(compare(coder1, far).paired == 0, "nor when nothing overlaps");

	// Intervals that overlap within a layer: the best partner first.
	auto nested = intervals("nested", {{0, 1.0, "long"}, {0.05, 0.95, "short"}, {2, 3, "next"}});
	auto single = intervals("single", {{0.05, 0.95, "short"}, {2, 3, "next"}});
	check(pairs(compare(nested, single)) == "1-0 2-1 ", "overlapping intervals: the closest partner is chosen");

	// Instants.
	auto t1 = instants("t1", {{1.00, "H"}, {2.00, "L"}, {3.00, "H"}});
	auto t2 = instants("t2", {{1.05, "H"}, {2.051, "L"}, {2.97, "L"}, {3.01, "H"}});
	r = compare(t1, t2);
	check(r.instants && pairs(r) == "0-0 2-3 ", "instants: 50 ms apart at most, the closest first");
	check(near(r.start.median, 0.030) && r.end.count == 0, "difference between times");
	AgreementOptions wide;
	wide.instant_tolerance = 0.1;
	check(pairs(compare(t1, t2, wide)) == "0-0 1-1 2-3 ", "with a larger tolerance");
}

static void test_symmetry()
{
	auto a = intervals("a", {{0, 0.2, "x"}, {0.2, 0.5, "y"}, {0.5, 0.9, "x"}, {1, 1.4, "z"}, {2, 2.1, "x"}});
	auto b = intervals("b", {{0.01, 0.22, "x"}, {0.22, 0.48, "x"}, {0.48, 0.7, "x"}, {0.7, 0.9, "x"}, {1.02, 1.4, "z"}});
	auto r = compare(a, b), s = compare(b, a);
	bool same = r.paired == s.paired && r.count1 == s.count2 && r.events.size() == s.events.size();
	std::map<intptr_t, intptr_t> partner;
	for (auto &e : r.events) if (e.paired()) partner[e.first] = e.second;
	for (auto &e : s.events) if (e.paired()) same &= (partner.count(e.second) && partner[e.second] == e.first);
	// The third interval of a (0.4 s) overlaps two intervals of b, for exactly half of its duration each time.
	check(pairs(r) == "0-0 1-1 3-4 ", "an interval covered by two halves has no partner");
	check(same, "exchanging the layers gives the same pairs");
	check(near(r.labels.kappa.kappa, s.labels.kappa.kappa, 1e-15) && near(r.labels.kappa.se, s.labels.kappa.se, 1e-15), "the same kappa");
	bool transposed = r.labels.table.size() == s.labels.table.size();
	for (auto &[cell, n] : r.labels.table) transposed &= s.labels.table.count({cell.second, cell.first}) && s.labels.table.at({cell.second, cell.first}) == n;
	check(transposed && r.labels.categories.size() == 3 && r.labels.categories[0] == "x", "the transposed table");
	check(near(r.start.median, -s.start.median) && near(r.start.median_absolute, s.start.median_absolute), "the opposite differences");
	auto confusions = r.labels.confusions();
	check(confusions.size() == 1 && confusions[0].second == 1 && r.labels.categories[confusions[0].first.first] == "y", "and the labels that differ are listed");
}

static void test_limits(Runtime &rt)
{
	Layer none("none", false);
	auto a = sequence("a", {"x", "y"});
	auto r = compare(none, none);
	check(r.events.empty() && std::isnan(r.event_agreement) && !r.labels.has_kappa() && r.pairing == PairingRule::Overlap, "two empty layers");
	r = compare(a, none);
	check(r.count1 == 2 && r.paired == 0 && r.event_agreement == 0 && std::isnan(r.labels.kappa.agreement), "an empty layer: no pair");
	check(!compare(sequence("a", {"x", "x"}), sequence("b", {"x", "x"})).labels.has_kappa(), "a single label: no kappa");

	check(contains(error_of([&] { compare(a, instants("t", {{1, "x"}})); }), "cannot be compared"), "layers of different types are refused");
	auto message = error_of([&] { compare(a, sequence("b", {"x"}), PairingRule::Order); });
	check(contains(message, "test:") && contains(message, "(2 and 1)"), "the order needs the same number of events");
	std::printf("   %s\n", message.c_str());

	// Pooling: the counts of the two recordings are added, not their kappas averaged.
	auto a1 = sequence("a1", {"x", "x", "y", "y"}), b1 = sequence("b1", {"x", "y", "y", "y"});
	auto a2 = sequence("a2", {"x", "y", "z"}), b2 = sequence("b2", {"x", "y", "x"});
	std::vector<LayerPair> two{{&a1, &b1, "1"}, {&a2, &b2, "2"}};
	r = compare_layers(two);
	auto pooled = kappa({{2, 1, 0}, {0, 3, 0}, {1, 0, 0}});
	check(r.paired == 7 && near(r.labels.kappa.kappa, pooled.kappa) && near(r.labels.kappa.se, pooled.se), "several recordings are pooled");
	check(r.events[4].source == 1 && r.events[4].first == 0, "and each event tells its recording");
	auto t = instants("t", {{1, "x"}});
	std::vector<LayerPair> mixed{{&a1, &b1, "1"}, {&t, &t, "2"}};
	check(!error_of([&] { compare_layers(mixed); }).empty(), "they must all be of the same type");

	// Fields of a protocol.
	Protocol codes(rt, String(CODES), Protocol::FromString{});
	AgreementOptions options;
	options.protocol = &codes;
	auto c1 = sequence("c1", {"e0", "e1", "a1", "E1", "u", "??", "e1"});
	auto c2 = sequence("c2", {"e1", "e1", "o1", "e1", "u", "e1", "e2"});
	r = compare(c1, c2, options);
	check(r.fields.size() == 2 && r.invalid_pairs == 2, "pairs with a label that does not follow the protocol are left out of the fields");
	check(r.fields[0].name == "Vowel" && r.fields[0].kappa.n == 5 && r.fields[0].kappa.kappa == 1, "labels with the same value agree (a1 and o1)");
	check(near(r.fields[1].kappa.agreement, 0.8) && r.fields[1].categories.size() == 3, "an empty optional field is a value");
	check(r.labels.kappa.n == 7 && near(r.labels.kappa.agreement, 3.0 / 7), "the whole labels are still compared, without case");
	check(near(compare(c1, c2).labels.kappa.agreement, 2.0 / 7), "case counts without a protocol");
}

static void test_dialog(Runtime &rt, const char *image)
{
	String dir = filesystem::join(filesystem::temp_directory(), "phon_test_layer_agreement");
	if (!filesystem::exists(dir)) filesystem::create_directory(dir);
	String path = filesystem::join(dir, "codes.TextGrid");
	{
		Array<Layer> layers;
		layers.append(instants("tones", {{0.5, "H"}}));
		layers.append(intervals("ana", {{0, 1, "e0"}, {1, 2, "e1"}, {2, 3, "e1"}, {3, 4, ""}, {4, 5, "a1"}, {5, 6, "e0"}}));
		layers.append(intervals("ben", {{0, 1, "e0"}, {1, 2, "e0"}, {2, 3.03, "e1"}, {3.03, 4, "e1"}, {4, 5, "a1"}, {5, 6, ""}}));
		layers.append(intervals("words", {{0, 6, "all"}}));
		write_textgrid(path, layers);
	}
	// In the project: a concordance is only read back if it has the annotations of its matches.
	path = Project::get()->import_file(path);
	auto annot = handle_cast<Annotation>(Project::get()->get(path));
	annot->open();
	auto codes = std::make_shared<Protocol>(rt, String(CODES), Protocol::FromString{});

	{
		CompareLayersDialog dlg(nullptr, annot, 1);
		auto *build = find<QPushButton>(dlg, QStringLiteral("Build concordance"));
		auto *boundaries = find<QCheckBox>(dlg, QStringLiteral("Boundaries that differ by more than"));
		auto *labels = find<QCheckBox>(dlg, QStringLiteral("Different labels"));
		auto *unpaired = find<QCheckBox>(dlg, QStringLiteral("Events found in one layer only"));
		auto *table = dlg.findChild<QTableWidget *>();
		auto combos = dlg.findChildren<QComboBox *>();
		check(build && boundaries && labels && unpaired && table && combos.size() >= 4, "the dialog has its widgets");
		if (!build || !boundaries || !labels || !unpaired || !table || combos.size() < 4) return;

		check(CompareLayersDialog::canCompare(*annot) && combos[0]->count() == 3, "the only layer of instants is not offered");
		check(dlg.firstLayer() == 1 && dlg.secondLayer() == 2, "it opens on the given layer and the next one of the same type");
		check(dlg.agreement().paired == 4 && dlg.agreement().count1 == 5 && build->isEnabled(), "and compares them");
		check(table->rowCount() == 3 && table->columnCount() == 3, "with a confusion table");
		dlg.selectProtocol(codes);
		check(dlg.agreement().fields.size() == 2, "choosing a protocol adds its fields");
		auto text = dlg.resultsAsText();
		check(text.contains(QStringLiteral("Realization")) && text.contains(QStringLiteral("ana")) && text.contains(QStringLiteral("75.0%")), "the results can be copied");
		std::printf("%s", text.toUtf8().constData());
		if (image)
		{
			auto name = QString::fromLocal8Bit(image);
			auto *tabs = dlg.findChild<QTabWidget *>();
			dlg.show();
			Theme::instance().setMode(ThemeMode::Light);
			QApplication::processEvents();
			dlg.grab().save(name + QStringLiteral("-light.png"));
			Theme::instance().setMode(ThemeMode::Dark);
			tabs->setCurrentIndex(1);
			QApplication::processEvents();
			dlg.grab().save(name + QStringLiteral("-dark.png"));
		}
		labels->setChecked(false);
		unpaired->setChecked(false);
		check(!build->isEnabled(), "without anything to list, no concordance can be built");
		boundaries->setChecked(true);
		check(build->isEnabled(), "a boundary moved by 30 ms can be listed");
		combos[0]->setCurrentIndex(2);
		check(dlg.firstLayer() == 3 && dlg.secondLayer() == 2 && dlg.agreement().paired == 0, "choosing another layer compares it");
	}

	AnnotationView view(annot);
	view.resize(1000, 600);
	view.show();
	QApplication::processEvents();
	bool built = false;
	Handle<Query> query;
	Handle<Concordance> conc;
	QObject::connect(&view, &AnnotationView::concordanceBuilt,
	                 [&](const Handle<Query> &q, const Handle<Concordance> &c) { built = true; query = q; conc = c; });
	QTimer::singleShot(0, [&]() {
		if (auto *dlg = qobject_cast<CompareLayersDialog *>(QApplication::activeModalWidget())) dlg->reject();
	});
	view.compareLayers(1);
	check(!built, "closing the dialog builds nothing");

	QTimer::singleShot(0, [&]() {
		auto *dlg = qobject_cast<CompareLayersDialog *>(QApplication::activeModalWidget());
		if (!dlg) return;
		find<QCheckBox>(*dlg, QStringLiteral("Boundaries that differ by more than"))->setChecked(true);
		find<QPushButton>(*dlg, QStringLiteral("Build concordance"))->click();
	});
	view.compareLayers(1);
	check(built && !query && conc, "Build concordance gives a concordance without a query");
	if (!conc) return;

	auto column = [&](const char *name) {
		std::vector<std::string> cells;
		for (intptr_t j = 0; j < conc->column_count(); j++)
		{
			if (!(conc->get_header(j) == name)) continue;
			for (intptr_t i = 0; i < conc->row_count(); i++)
			{
				auto cell = conc->get_cell(i, j);
				cells.emplace_back(cell.data(), cell.size());
			}
		}
		return cells;
	};
	typedef std::vector<std::string> V;
	check(column("Disagreement") == V{"label", "boundary", "only in ben", "only in ana"}, "one row per disagreement, in chronological order");
	check(column("Label 1") == V{"e1", "e1", "", "e0"} && column("Label 2") == V{"e0", "e1", "e1", ""}, "with both labels");
	auto ends = column("End difference");
	check(ends.size() == 4 && ends[1] == "30", "and the differences in ms");
	for (auto &cell : ends) std::printf("   end difference: %s\n", cell.c_str());

	// The concordance is an ordinary document: it can be saved and read again.
	String conc_path = filesystem::join(dir, "disagreements.phon-conc");
	conc->set_path(conc_path, false);
	conc->save();
	auto copy = Handle<Concordance>::make(nullptr, conc_path);
	copy->open();
	check(copy->row_count() == 4 && copy->column_count() == conc->column_count(), "it is read back as it was saved");
}

int main(int argc, char **argv)
{
	QApplication app(argc, argv);
	app.setOrganizationName(QStringLiteral("phonometrica-test")); // the dialog remembers the protocol in QSettings
	app.setApplicationName(QStringLiteral("test_layer_agreement"));
	QSettings().clear();
	std::setlocale(LC_NUMERIC, "C");

	Runtime rt;
	Project::preinitialize(rt);
	Project::create(rt);
	{
		Table concordance;
		concordance.set(Variant::make(String("context_length")), Variant::make(intptr_t(20)));
		Table settings;
		settings.set(Variant::make(String("concordance")), Variant::make(concordance));
		Table phon_namespace;
		phon_namespace.set(Variant::make(String("settings")), Variant::make(settings));
		rt.add_global("phon", Variant::make(phon_namespace));
	}
	Settings::initialize(&rt, String(argv[0]));
	if (argc > 1) Theme::instance().initialize(app);

	test_kappa();
	test_pairing();
	test_symmetry();
	test_limits(rt);
	test_dialog(rt, argc > 1 ? argv[1] : nullptr);

	std::printf("%s\n", g_failures ? "FAILURES" : "all ok");
	return g_failures != 0;
}
