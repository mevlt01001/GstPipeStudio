// drawerpage_contract_test.cpp – runs the DrawerPage contract against all 5 concrete pages.
#include <QtTest>

#include "capspage.h"
#include "drawerpagecontract.h"
#include "pickerpage.h"
#include "propertypage.h"
#include "templatepage.h"
#include "templateparamspage.h"

class DrawerPageContractTest : public QObject {
    Q_OBJECT
private slots:
    void testPages_data() {
        QTest::addColumn<QString>("kind");
        QTest::newRow("CapsPage") << QString("caps");
        QTest::newRow("TemplatePage") << QString("template");
        QTest::newRow("PickerPage") << QString("picker");
        QTest::newRow("PropertyPage") << QString("property");
        QTest::newRow("TemplateParamsPage") << QString("templateparams");
    }

    void testPages() {
        QFETCH(QString, kind);
        contract::DrawerPageCase c;
        c.name = kind;

        if (kind == "caps") {
            c.make = [] {
                CapsPageInput in;
                return std::make_unique<CapsPage>(in);
            };
        } else if (kind == "template") {
            c.make = [] {
                TemplatePageInput in;
                in.name = "MyTemplate";
                return std::make_unique<TemplatePage>(in);
            };
        } else if (kind == "picker") {
            c.make = [] {
                PickerData data;
                gps::FactoryEntry entry;
                entry.factory = "videotestsrc";
                entry.longName = "Video Test Source";
                entry.klass = "Source/Video";
                data.candidates.push_back(entry);
                return std::make_unique<PickerPage>(data);
            };
        } else if (kind == "property") {
            c.expectFocusSearchIgnored = true;
            c.make = [] {
                PropertyPageInput in;
                in.info.entry.factory = "videotestsrc";
                PropertyInfo prop;
                prop.name = "num-buffers";
                prop.kind = "int";
                prop.typeName = "gint";
                prop.readable = true;
                prop.writable = true;
                in.info.properties.push_back(prop);
                return std::make_unique<PropertyPage>(in);
            };
        } else {
            c.make = [] {
                std::vector<TemplateParam> params;
                TemplateParam p;
                p.param = {"count", "videotestsrc_1", "num-buffers"};
                PropertyInfo prop;
                prop.name = "num-buffers";
                prop.kind = "int";
                prop.typeName = "gint";
                prop.readable = true;
                prop.writable = true;
                p.property = prop;
                params.push_back(p);
                return std::make_unique<TemplateParamsPage>(params);
            };
        }

        contract::runDrawerPageContract(c);
    }
};

QTEST_MAIN(DrawerPageContractTest)
#include "drawerpage_contract_test.moc"
