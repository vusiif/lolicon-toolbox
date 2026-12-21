#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <cmath>
#include <cstdint>
#include <zlib.h>

#include "theme/ThemeColorMath.h"
#include "theme/ThemeManager.h"
#include "theme/ThemeManifest.h"
#include "theme/ThemePackage.h"

using namespace theme;

namespace {

void appendU16(QByteArray& out, std::uint16_t v) {
    out.append(static_cast<char>(v & 0xFFu));
    out.append(static_cast<char>((v >> 8) & 0xFFu));
}

void appendU32(QByteArray& out, std::uint32_t v) {
    out.append(static_cast<char>(v & 0xFFu));
    out.append(static_cast<char>((v >> 8) & 0xFFu));
    out.append(static_cast<char>((v >> 16) & 0xFFu));
    out.append(static_cast<char>((v >> 24) & 0xFFu));
}

std::uint32_t zipCrc32(const QByteArray& data) {
    return static_cast<std::uint32_t>(
        crc32(crc32(0L, Z_NULL, 0),
              reinterpret_cast<const Bytef*>(data.constData()),
              static_cast<uInt>(data.size())));
}

struct ZipSpec {
    QByteArray name;
    QByteArray payload;
    std::uint16_t method = 0;
    std::uint16_t flags = 0x0800u;
    std::uint16_t versionMadeBy = 20u;
    std::uint32_t externalAttrs = 0u;
    bool overrideCrc = false;
    std::uint32_t crcValue = 0u;
    bool overrideUncompressed = false;
    std::uint32_t uncompressedValue = 0u;
};

QByteArray deflateRaw(const QByteArray& input) {
    z_stream strm{};
    if (deflateInit2(&strm, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
        return {};
    }
    strm.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(input.constData()));
    strm.avail_in = static_cast<uInt>(input.size());
    QByteArray out(static_cast<qsizetype>(deflateBound(&strm, static_cast<uLong>(input.size()))), '\0');
    strm.next_out = reinterpret_cast<Bytef*>(out.data());
    strm.avail_out = static_cast<uInt>(out.size());
    const int res = deflate(&strm, Z_FINISH);
    out.resize(static_cast<qsizetype>(strm.total_out));
    deflateEnd(&strm);
    return (res == Z_STREAM_END) ? out : QByteArray{};
}

QByteArray buildZip(const QList<ZipSpec>& specs) {
    QByteArray zip;
    QByteArray cd;
    for (const auto& s : specs) {
        const QByteArray stored = (s.method == 8) ? deflateRaw(s.payload) : s.payload;
        const std::uint32_t crc = s.overrideCrc ? s.crcValue : zipCrc32(s.payload);
        const std::uint32_t compSize = static_cast<std::uint32_t>(stored.size());
        const std::uint32_t uncompSize =
            s.overrideUncompressed ? s.uncompressedValue : static_cast<std::uint32_t>(s.payload.size());
        const std::uint32_t localOffset = static_cast<std::uint32_t>(zip.size());

        appendU32(zip, 0x04034b50u);
        appendU16(zip, 20u);
        appendU16(zip, s.flags);
        appendU16(zip, s.method);
        appendU16(zip, 0u);
        appendU16(zip, 0u);
        appendU32(zip, crc);
        appendU32(zip, compSize);
        appendU32(zip, uncompSize);
        appendU16(zip, static_cast<std::uint16_t>(s.name.size()));
        appendU16(zip, 0u);
        zip.append(s.name);
        zip.append(stored);

        appendU32(cd, 0x02014b50u);
        appendU16(cd, s.versionMadeBy);
        appendU16(cd, 20u);
        appendU16(cd, s.flags);
        appendU16(cd, s.method);
        appendU16(cd, 0u);
        appendU16(cd, 0u);
        appendU32(cd, crc);
        appendU32(cd, compSize);
        appendU32(cd, uncompSize);
        appendU16(cd, static_cast<std::uint16_t>(s.name.size()));
        appendU16(cd, 0u);
        appendU16(cd, 0u);
        appendU16(cd, 0u);
        appendU16(cd, 0u);
        appendU32(cd, s.externalAttrs);
        appendU32(cd, localOffset);
        cd.append(s.name);
    }
    const std::uint32_t cdOffset = static_cast<std::uint32_t>(zip.size());
    zip.append(cd);
    appendU32(zip, 0x06054b50u);
    appendU16(zip, 0u);
    appendU16(zip, 0u);
    appendU16(zip, static_cast<std::uint16_t>(specs.size()));
    appendU16(zip, static_cast<std::uint16_t>(specs.size()));
    appendU32(zip, static_cast<std::uint32_t>(cd.size()));
    appendU32(zip, cdOffset);
    appendU16(zip, 0u);
    return zip;
}

bool writeFile(const QString& path, const QByteArray& bytes) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        return false;
    }
    return f.write(bytes) == bytes.size();
}

QByteArray sampleManifestBytes(const QString& id = QStringLiteral("sample-theme")) {
    ThemeManifest m = ThemeManifest::builtinClassic();
    m.id = id;
    m.builtIn = false;
    m.name = {{QStringLiteral("en"), QStringLiteral("Sample Theme")},
              {QStringLiteral("zh_CN"), QStringLiteral("示例主题")}};
    return QJsonDocument(m.toJson()).toJson(QJsonDocument::Indented);
}

double shortestHueDiffDeg(double a, double b) {
    double d = std::fmod(std::abs(a - b), 360.0);
    return (d > 180.0) ? (360.0 - d) : d;
}

} // namespace

class TestTheme : public QObject {
    Q_OBJECT

private slots:
    void colorMathContrastAndLuminance();
    void colorMathRampsAndBrandGeneration();
    void manifestRoundTripAndValidation();
    void packageRoundTripAndOverwriteProtection();
    void packageSecurityRejections();
    void qssSanitizerAndTokens();
    void managerLifecycleAndPreview();
    void officialThemesWcagGate();
};

void TestTheme::colorMathContrastAndLuminance() {
    QCOMPARE(ThemeColorMath::relativeLuminance(QColor(0, 0, 0)), 0.0);
    QCOMPARE(ThemeColorMath::relativeLuminance(QColor(255, 255, 255)), 1.0);
    QVERIFY(std::abs(ThemeColorMath::contrastRatio(QColor(0, 0, 0), QColor(255, 255, 255)) - 21.0) < 1e-6);
    QVERIFY(std::abs(ThemeColorMath::contrastRatio(QColor(255, 255, 255), QColor(0, 0, 0)) - 21.0) < 1e-6);
    QVERIFY(std::abs(ThemeColorMath::contrastRatio(QColor(120, 80, 200), QColor(120, 80, 200)) - 1.0) < 1e-6);

    QCOMPARE(ThemeColorMath::blend(QColor(0, 0, 0), QColor(255, 100, 50), 0.0), QColor(0, 0, 0));
    QCOMPARE(ThemeColorMath::blend(QColor(0, 0, 0), QColor(255, 100, 50), 1.0), QColor(255, 100, 50));
    QCOMPARE(ThemeColorMath::blend(QColor(0, 0, 0), QColor(200, 100, 50), 0.5), QColor(100, 50, 25));
    QCOMPARE(ThemeColorMath::blend(QColor(10, 20, 30), QColor(200, 210, 220), -1.0), QColor(10, 20, 30));
    QCOMPARE(ThemeColorMath::blend(QColor(10, 20, 30), QColor(200, 210, 220), 2.0), QColor(200, 210, 220));

    const QColor adjustedLight = ThemeColorMath::ensureContrast(QColor(0x99, 0xAA, 0xCC), QColor(0xFF, 0xFF, 0xFF), 4.5);
    QVERIFY(ThemeColorMath::contrastRatio(adjustedLight, QColor(0xFF, 0xFF, 0xFF)) >= 4.5);

    const QColor adjustedDark = ThemeColorMath::ensureContrast(QColor(0x33, 0x44, 0x66), QColor(0x18, 0x18, 0x1B), 4.5);
    QVERIFY(ThemeColorMath::contrastRatio(adjustedDark, QColor(0x18, 0x18, 0x1B)) >= 4.5);

    const QColor adjustedAaa = ThemeColorMath::ensureContrast(QColor(0x70, 0x70, 0x70), QColor(0xFF, 0xFF, 0xFF), 7.0);
    QVERIFY(ThemeColorMath::contrastRatio(adjustedAaa, QColor(0xFF, 0xFF, 0xFF)) >= 7.0);

    // Translucent foreground is measured after compositing over background.
    const QColor semiDark(0x60, 0x60, 0x60, 180);
    const QColor adjustedSemi = ThemeColorMath::ensureContrast(semiDark, QColor(0xFF, 0xFF, 0xFF), 4.5);
    QCOMPARE(adjustedSemi.alpha(), 180);
    const double a = adjustedSemi.alphaF();
    const QColor composited(qRound(adjustedSemi.red() * a + 255 * (1.0 - a)),
                            qRound(adjustedSemi.green() * a + 255 * (1.0 - a)),
                            qRound(adjustedSemi.blue() * a + 255 * (1.0 - a)));
    QVERIFY(ThemeColorMath::contrastRatio(composited, QColor(0xFF, 0xFF, 0xFF)) >= 4.5);
}

void TestTheme::colorMathRampsAndBrandGeneration() {
    const QList<int> expectedKeys = {50, 100, 200, 300, 400, 500, 600, 700, 800, 900, 950};
    const QColor base(0x3B, 0x82, 0xF6);
    const ColorRamp ramp = ThemeColorMath::generateColorRamp(base);
    QCOMPARE(ramp.shades.keys(), expectedKeys);
    QCOMPARE(ramp.shades.value(500), base);
    QVERIFY(ramp.shades.value(50).lightnessF() > ramp.shades.value(500).lightnessF());
    QVERIFY(ramp.shades.value(500).lightnessF() > ramp.shades.value(950).lightnessF());

    const double baseHue = base.toHsl().hslHueF() * 360.0;
    for (const int key : expectedKeys) {
        const QColor c = ramp.shades.value(key);
        QVERIFY(c.isValid());
        if (c.toHsl().hslHueF() >= 0.0) {
            QVERIFY(shortestHueDiffDeg(c.toHsl().hslHueF() * 360.0, baseHue) <= 20.5);
        }
    }

    for (const auto temp : {GreyTemperature::Cool, GreyTemperature::Neutral, GreyTemperature::Warm}) {
        const ColorRamp neutral = ThemeColorMath::generateNeutralRamp(temp);
        QCOMPARE(neutral.shades.keys(), expectedKeys);
        QVERIFY(neutral.shades.value(50).lightnessF() > neutral.shades.value(950).lightnessF());
        if (temp == GreyTemperature::Neutral) {
            QCOMPARE(neutral.shades.value(500).toHsl().hslSaturation(), 0);
        }
    }

    const QList<QColor> brands = {
        QColor(0x3B, 0x82, 0xF6),
        QColor(0x10, 0xB9, 0x81),
        QColor(0xF5, 0x9E, 0x0B),
        QColor(0xEC, 0x48, 0x99),
        QColor(0x63, 0x66, 0xF1),
    };
    for (const QColor& brand : brands) {
        for (const auto temp : {GreyTemperature::Cool, GreyTemperature::Neutral, GreyTemperature::Warm}) {
            for (const bool dark : {false, true}) {
                const ThemePalette p = ThemePalette::generateFromBrand(brand, temp, dark);
                QVERIFY(ThemeColorMath::contrastRatio(p.textPrimary, p.surfaceBg) >= 4.5);
                QVERIFY(ThemeColorMath::contrastRatio(p.textSecondary, p.surfaceBg) >= 4.5);
                QVERIFY(ThemeColorMath::contrastRatio(p.textMuted, p.surfaceBg) >= 4.5);
                QVERIFY(ThemeColorMath::contrastRatio(p.primaryText, p.primary) >= 4.5);
                QVERIFY(ThemeColorMath::contrastRatio(p.primaryTintText, p.primaryTint) >= 4.5);
            }
        }
    }

    const ThemePalette cl = ThemePalette::classicLight();
    const ThemePalette cd = ThemePalette::classicDark();
    QVERIFY(ThemeColorMath::contrastRatio(cl.textPrimary, cl.surfaceBg) >= 4.5);
    QVERIFY(ThemeColorMath::contrastRatio(cl.textMuted, cl.surfaceBg) >= 4.5);
    QVERIFY(ThemeColorMath::contrastRatio(cl.primaryText, cl.primary) >= 4.5);
    QVERIFY(ThemeColorMath::contrastRatio(cd.textPrimary, cd.surfaceBg) >= 4.5);
    QVERIFY(ThemeColorMath::contrastRatio(cd.textMuted, cd.surfaceBg) >= 4.5);
    QVERIFY(ThemeColorMath::contrastRatio(cd.primaryText, cd.primary) >= 4.5);
    QCOMPARE(cl.tokenMap().size(), 17);
    QVERIFY(cl.tokenMap().contains(QStringLiteral("shell_bg")));
    QVERIFY(cl.tokenMap().contains(QStringLiteral("primary_tint_text")));
}

void TestTheme::manifestRoundTripAndValidation() {
    QVERIFY(ThemeManifest::isValidId(QStringLiteral("classic")));
    QVERIFY(ThemeManifest::isValidId(QStringLiteral("a")));
    QVERIFY(ThemeManifest::isValidId(QStringLiteral("ocean_dark-2")));
    QVERIFY(!ThemeManifest::isValidId(QString()));
    QVERIFY(!ThemeManifest::isValidId(QStringLiteral("Upper")));
    QVERIFY(!ThemeManifest::isValidId(QStringLiteral("-leading-dash")));
    QVERIFY(!ThemeManifest::isValidId(QStringLiteral("bad/id")));
    QVERIFY(!ThemeManifest::isValidId(QStringLiteral("trailing\n")));
    QVERIFY(!ThemeManifest::isValidId(QString(49, u'a')));

    ThemeManifest original = ThemeManifest::builtinClassic();
    original.id = QStringLiteral("midnight-ocean");
    original.author = QStringLiteral("Tester");
    original.defaultMode = QStringLiteral("dark");
    original.metrics.radiusMd = 10;
    original.layout.sidebarWidth = 260;
    original.builtIn = false;

    QString err;
    QStringList warnings;
    const auto parsed = ThemeManifest::fromJson(original.toJson(), &err, &warnings);
    QVERIFY2(parsed.has_value(), qPrintable(err));
    QVERIFY(warnings.isEmpty());
    QCOMPARE(parsed->id, original.id);
    QCOMPARE(parsed->author, original.author);
    QCOMPARE(parsed->defaultMode, QStringLiteral("dark"));
    QCOMPARE(parsed->metrics.radiusMd, 10);
    QCOMPARE(parsed->layout.sidebarWidth, 260);
    QCOMPARE(parsed->light.tokenMap(), original.light.tokenMap());
    QCOMPARE(parsed->dark.tokenMap(), original.dark.tokenMap());
    QCOMPARE(parsed->accents.size(), original.accents.size());

    // Localization fallback: zh_Hant_TW -> zh_Hant -> zh -> en -> id.
    QCOMPARE(parsed->localizedName(QStringLiteral("zh_CN")), QStringLiteral("经典"));
    QCOMPARE(parsed->localizedName(QStringLiteral("zh-CN")), QStringLiteral("经典"));
    QCOMPARE(parsed->localizedName(QStringLiteral("fr_FR")), QStringLiteral("Classic"));
    ThemeManifest bcp = *parsed;
    bcp.name = {{QStringLiteral("en"), QStringLiteral("English")},
                {QStringLiteral("zh"), QStringLiteral("通用中文")},
                {QStringLiteral("zh_Hant"), QStringLiteral("繁體中文")}};
    QCOMPARE(bcp.localizedName(QStringLiteral("zh_Hant_TW")), QStringLiteral("繁體中文"));
    QCOMPARE(bcp.localizedName(QStringLiteral("zh-Hans-CN")), QStringLiteral("通用中文"));
    ThemeManifest idOnly = *parsed;
    idOnly.name.clear();
    QCOMPARE(idOnly.localizedName(QStringLiteral("zh_CN")), idOnly.id);

    // Selecting an accent matching base.primary preserves hand-tuned palette tokens.
    ThemeManifest handTuned = ThemeManifest::builtinClassic();
    handTuned.light.primaryTint = QColor(0xE1, 0xEE, 0xF9);
    handTuned.light.primaryTintText = QColor(0x00, 0x3D, 0x73);
    const ThemePalette preserved = handTuned.effectivePalette(false, QStringLiteral("blue"));
    QCOMPARE(preserved.primaryTint, handTuned.light.primaryTint);
    QCOMPARE(preserved.primaryTintText, handTuned.light.primaryTintText);

    // Reject bad schema_version and invalid id.
    QJsonObject badSchema = original.toJson();
    badSchema.insert(QStringLiteral("schema_version"), 2);
    QVERIFY(!ThemeManifest::fromJson(badSchema, &err).has_value());

    QJsonObject badId = original.toJson();
    badId.insert(QStringLiteral("id"), QStringLiteral("../evil"));
    QVERIFY(!ThemeManifest::fromJson(badId, &err).has_value());

    // Graceful fallbacks and clamping.
    QJsonObject messy;
    messy.insert(QStringLiteral("schema_version"), 1);
    messy.insert(QStringLiteral("id"), QStringLiteral("messy-theme"));
    messy.insert(QStringLiteral("layout"), QJsonObject{
        {QStringLiteral("shell"), QStringLiteral("spaceship")},
        {QStringLiteral("home_layout"), QStringLiteral("masonry")},
        {QStringLiteral("sidebar_width"), 999},
    });
    messy.insert(QStringLiteral("metrics"), QJsonObject{
        {QStringLiteral("radius_sm"), -5},
        {QStringLiteral("radius_lg"), 50},
        {QStringLiteral("border_width"), 9},
    });
    messy.insert(QStringLiteral("light"), QJsonObject{
        {QStringLiteral("primary"), QStringLiteral("not-a-color")},
    });
    QStringList messyWarnings;
    const auto fallback = ThemeManifest::fromJson(messy, &err, &messyWarnings);
    QVERIFY2(fallback.has_value(), qPrintable(err));
    QVERIFY(!messyWarnings.isEmpty());
    QCOMPARE(fallback->layout.shell, QStringLiteral("classic"));
    QCOMPARE(fallback->layout.homeLayout, QStringLiteral("cards"));
    QCOMPARE(fallback->layout.sidebarWidth, 320);
    QCOMPARE(fallback->metrics.radiusSm, 0);
    QCOMPARE(fallback->metrics.radiusLg, 20);
    QCOMPARE(fallback->metrics.borderWidth, 3);
    QCOMPARE(fallback->light.primary, ThemePalette::classicLight().primary);

    // Accent override ensures WCAG contrast.
    const ThemePalette accented = parsed->effectivePalette(false, QStringLiteral("violet"));
    QCOMPARE(accented.primary, QColor(0x6A, 0x4C, 0xD4));
    QVERIFY(ThemeColorMath::contrastRatio(accented.primaryText, accented.primary) >= 4.5);
    QVERIFY(ThemeColorMath::contrastRatio(accented.primaryTintText, accented.primaryTint) >= 4.5);

    // Nested palettes format & extended built-in layout/metric enums parse without warnings.
    QJsonObject nested = original.toJson();
    nested.insert(QStringLiteral("layout"), QJsonObject{
        {QStringLiteral("shell"), QStringLiteral("sidebar")},
        {QStringLiteral("home_layout"), QStringLiteral("chapters")},
        {QStringLiteral("sidebar_width"), 244},
        {QStringLiteral("density"), QStringLiteral("spacious")},
    });
    QJsonObject nestedMetrics = nested.value(QStringLiteral("metrics")).toObject();
    nestedMetrics.insert(QStringLiteral("shadow_style"), QStringLiteral("soft"));
    nested.insert(QStringLiteral("metrics"), nestedMetrics);
    QStringList nestedWarnings;
    const auto nestedParsed = ThemeManifest::fromJson(nested, &err, &nestedWarnings);
    QVERIFY2(nestedParsed.has_value(), qPrintable(err));
    QVERIFY(nestedWarnings.isEmpty());
    QCOMPARE(nestedParsed->layout.shell, QStringLiteral("sidebar"));
    QCOMPARE(nestedParsed->layout.homeLayout, QStringLiteral("chapters"));
    QCOMPARE(nestedParsed->layout.density, QStringLiteral("spacious"));
    QCOMPARE(nestedParsed->metrics.shadowStyle, QStringLiteral("soft"));
    QCOMPARE(nestedParsed->metrics.typography, QStringLiteral("sans"));
    QCOMPARE(nestedParsed->metrics.buttonStyle, QStringLiteral("fluent"));

    // Extended v1.1 shells, home layouts, typography, and button styles parse cleanly.
    for (const auto& [shell, home, typo, btn] : QList<std::tuple<QString, QString, QString, QString>>{
             {QStringLiteral("workbench"), QStringLiteral("workbench"), QStringLiteral("mono"), QStringLiteral("flat")},
             {QStringLiteral("top-nav"), QStringLiteral("chapters"), QStringLiteral("serif"), QStringLiteral("flat")},
             {QStringLiteral("rail-drawer"), QStringLiteral("matrix"), QStringLiteral("mono"), QStringLiteral("industrial")},
             {QStringLiteral("inset-canvas"), QStringLiteral("bento"), QStringLiteral("sans"), QStringLiteral("pill")}}) {
        QJsonObject ext = original.toJson();
        QJsonObject lObj = ext.value(QStringLiteral("layout")).toObject();
        lObj.insert(QStringLiteral("shell"), shell);
        lObj.insert(QStringLiteral("home_layout"), home);
        ext.insert(QStringLiteral("layout"), lObj);
        QJsonObject mObj = ext.value(QStringLiteral("metrics")).toObject();
        mObj.insert(QStringLiteral("typography"), typo);
        mObj.insert(QStringLiteral("button_style"), btn);
        ext.insert(QStringLiteral("metrics"), mObj);
        QStringList extWarnings;
        const auto extParsed = ThemeManifest::fromJson(ext, &err, &extWarnings);
        QVERIFY2(extParsed.has_value(), qPrintable(err));
        QVERIFY(extWarnings.isEmpty());
        QCOMPARE(extParsed->layout.shell, shell);
        QCOMPARE(extParsed->layout.homeLayout, home);
        QCOMPARE(extParsed->metrics.typography, typo);
        QCOMPARE(extParsed->metrics.buttonStyle, btn);
    }

    // Invalid typography / button_style fall back gracefully with warnings.
    QJsonObject badMetrics = original.toJson();
    QJsonObject bmObj = badMetrics.value(QStringLiteral("metrics")).toObject();
    bmObj.insert(QStringLiteral("typography"), QStringLiteral("comic-sans"));
    bmObj.insert(QStringLiteral("button_style"), QStringLiteral("3d-bevel"));
    badMetrics.insert(QStringLiteral("metrics"), bmObj);
    QStringList bmWarnings;
    const auto bmParsed = ThemeManifest::fromJson(badMetrics, &err, &bmWarnings);
    QVERIFY2(bmParsed.has_value(), qPrintable(err));
    QCOMPARE(bmWarnings.size(), 2);
    QCOMPARE(bmParsed->metrics.typography, QStringLiteral("sans"));
    QCOMPARE(bmParsed->metrics.buttonStyle, QStringLiteral("fluent"));
}

void TestTheme::packageRoundTripAndOverwriteProtection() {
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    ThemeManifest m = ThemeManifest::builtinClassic();
    m.id = QStringLiteral("forest-pkg");
    m.builtIn = false;
    m.overrideQss = QStringLiteral("QPushButton { background: {{primary}}; border-radius: {{radius_md}}px; }");

    // Minimal valid 24-byte PNG header (16x16 IHDR).
    const QByteArray fakePng = QByteArray::fromHex(
        "89504e470d0a1a0a0000000d494844520000001000000010");
    const QString zipPath = tmp.filePath(QStringLiteral("forest.tbtheme"));
    QString err;
    QVERIFY2(ThemePackage::exportPackage(m, zipPath, &err, {{QStringLiteral("assets/badge.png"), fakePng}}),
             qPrintable(err));

    const auto inspected = ThemePackage::inspectPackage(zipPath);
    QVERIFY2(inspected.ok, qPrintable(inspected.error));
    QCOMPARE(inspected.manifest.id, QStringLiteral("forest-pkg"));
    QCOMPARE(inspected.manifest.overrideQss, m.overrideQss);
    QCOMPARE(inspected.files.value(QStringLiteral("assets/badge.png")), fakePng);

    // Export compresses >2 MB compressible payload under MaxArchiveBytes using deflate.
    QByteArray bigCompressiblePng = fakePng;
    bigCompressiblePng.append(QByteArray(2500 * 1024, '\0'));
    const QString bigZipPath = tmp.filePath(QStringLiteral("big-deflate.tbtheme"));
    QVERIFY2(ThemePackage::exportPackage(m, bigZipPath, &err,
                                         {{QStringLiteral("assets/big.png"), bigCompressiblePng}}),
             qPrintable(err));
    QVERIFY(QFileInfo(bigZipPath).size() < ThemePackage::MaxArchiveBytes);
    const auto bigInspected = ThemePackage::inspectPackage(bigZipPath);
    QVERIFY2(bigInspected.ok, qPrintable(bigInspected.error));
    QCOMPARE(bigInspected.files.value(QStringLiteral("assets/big.png")).size(), bigCompressiblePng.size());

    // NewOnly overwrite refusal.
    const QByteArray originalBytes = [&]() {
        QFile f(zipPath);
        if (!f.open(QIODevice::ReadOnly)) return QByteArray{};
        return f.readAll();
    }();
    QVERIFY(!ThemePackage::exportPackage(m, zipPath, &err));
    QVERIFY(!err.isEmpty());
    QFile check(zipPath);
    QVERIFY(check.open(QIODevice::ReadOnly));
    QCOMPARE(check.readAll(), originalBytes);

    // Deflate-compressed valid archive support.
    const QString deflatePath = tmp.filePath(QStringLiteral("deflate.tbtheme"));
    const QByteArray deflateZip = buildZip({
        {QByteArrayLiteral("theme.json"), sampleManifestBytes(QStringLiteral("deflate-theme")), 8},
        {QByteArrayLiteral("override.qss"), QByteArrayLiteral("QWidget { color: {{text_primary}}; }"), 8},
    });
    QVERIFY(writeFile(deflatePath, deflateZip));
    const auto deflateRes = ThemePackage::inspectPackage(deflatePath);
    QVERIFY2(deflateRes.ok, qPrintable(deflateRes.error));
    QCOMPARE(deflateRes.manifest.id, QStringLiteral("deflate-theme"));
}

void TestTheme::packageSecurityRejections() {
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    const QByteArray manifest = sampleManifestBytes();

    auto checkRejected = [&](const QString& name, const QList<ZipSpec>& specs) {
        const QString path = tmp.filePath(name);
        QVERIFY(writeFile(path, buildZip(specs)));
        const auto res = ThemePackage::inspectPackage(path);
        QVERIFY2(!res.ok, qPrintable(QStringLiteral("Expected rejection for %1").arg(name)));
    };

    checkRejected(QStringLiteral("zipslip.tbtheme"), {
        {QByteArrayLiteral("theme.json"), manifest},
        {QByteArrayLiteral("../evil.txt"), QByteArrayLiteral("boom")},
    });
    checkRejected(QStringLiteral("abs.tbtheme"), {
        {QByteArrayLiteral("theme.json"), manifest},
        {QByteArrayLiteral("/etc/passwd.json"), QByteArrayLiteral("{}")},
    });
    checkRejected(QStringLiteral("backslash.tbtheme"), {
        {QByteArrayLiteral("theme.json"), manifest},
        {QByteArrayLiteral("sub\\file.json"), QByteArrayLiteral("{}")},
    });
    checkRejected(QStringLiteral("drive.tbtheme"), {
        {QByteArrayLiteral("theme.json"), manifest},
        {QByteArrayLiteral("C:/evil.json"), QByteArrayLiteral("{}")},
    });
    checkRejected(QStringLiteral("exe.tbtheme"), {
        {QByteArrayLiteral("theme.json"), manifest},
        {QByteArrayLiteral("payload.exe"), QByteArrayLiteral("MZ")},
    });
    checkRejected(QStringLiteral("badcrc.tbtheme"), {
        {QByteArrayLiteral("theme.json"), manifest, 0, 0x0800u, 20u, 0u, true, 0xDEADBEEFu},
    });
    checkRejected(QStringLiteral("oversized.tbtheme"), {
        {QByteArrayLiteral("theme.json"), manifest, 0, 0x0800u, 20u, 0u, false, 0u, true,
         static_cast<std::uint32_t>(ThemePackage::MaxManifestBytes + 1)},
    });
    checkRejected(QStringLiteral("encrypted.tbtheme"), {
        {QByteArrayLiteral("theme.json"), manifest, 0, 0x0801u},
    });
    checkRejected(QStringLiteral("symlink.tbtheme"), {
        {QByteArrayLiteral("theme.json"), manifest, 0, 0x0800u, static_cast<std::uint16_t>((3u << 8) | 20u),
         0xA1FF0000u},
    });
    checkRejected(QStringLiteral("duplicate.tbtheme"), {
        {QByteArrayLiteral("theme.json"), manifest},
        {QByteArrayLiteral("THEME.JSON"), manifest},
    });
    checkRejected(QStringLiteral("missing_manifest.tbtheme"), {
        {QByteArrayLiteral("override.qss"), QByteArrayLiteral("QWidget {}")},
    });
    checkRejected(QStringLiteral("evil_qss.tbtheme"), {
        {QByteArrayLiteral("theme.json"), manifest},
        {QByteArrayLiteral("override.qss"),
         QByteArrayLiteral("QWidget { border-image: url(\"https://evil.example/x.png\"); }")},
    });
    checkRejected(QStringLiteral("reserved_con.tbtheme"), {
        {QByteArrayLiteral("theme.json"), manifest},
        {QByteArrayLiteral("CON.json"), QByteArrayLiteral("{}")},
    });
    checkRejected(QStringLiteral("reserved_nul.tbtheme"), {
        {QByteArrayLiteral("theme.json"), manifest},
        {QByteArrayLiteral("assets/nul.png"), QByteArray::fromHex("89504e470d0a1a0a0000000d494844520000001000000010")},
    });
    checkRejected(QStringLiteral("trailing_dot.tbtheme"), {
        {QByteArrayLiteral("theme.json"), manifest},
        {QByteArrayLiteral("assets./a.json"), QByteArrayLiteral("{}")},
    });
    checkRejected(QStringLiteral("darwin_symlink.tbtheme"), {
        {QByteArrayLiteral("theme.json"), manifest, 0, 0x0800u, static_cast<std::uint16_t>((19u << 8) | 20u),
         0xA1FF0000u},
    });
    checkRejected(QStringLiteral("ntfs_reparse.tbtheme"), {
        {QByteArrayLiteral("theme.json"), manifest, 0, 0x0800u, 20u, 0x0400u},
    });
    checkRejected(QStringLiteral("invalid_utf8_name.tbtheme"), {
        {QByteArrayLiteral("theme.json"), manifest},
        {QByteArray("\xff\xfe.json", 7), QByteArrayLiteral("{}")},
    });
    // Oversized PNG header (5000x100 IHDR) must be rejected before decode.
    checkRejected(QStringLiteral("png_bomb.tbtheme"), {
        {QByteArrayLiteral("theme.json"), manifest},
        {QByteArrayLiteral("assets/bomb.png"),
         QByteArray::fromHex("89504e470d0a1a0a0000000d494844520000138800000064")},
    });
    // Truncated WebP header must be rejected.
    checkRejected(QStringLiteral("bad_webp.tbtheme"), {
        {QByteArrayLiteral("theme.json"), manifest},
        {QByteArrayLiteral("assets/bad.webp"), QByteArrayLiteral("RIFF0000WEBPVP8X")},
    });

    // LFH/CD mismatch (method differs between local header and central directory).
    {
        QByteArray badLfh = buildZip({{QByteArrayLiteral("theme.json"), manifest, 0}});
        // Overwrite LFH compression method (offset 8..9) from 0 to 8.
        badLfh[8] = static_cast<char>(8);
        const QString path = tmp.filePath(QStringLiteral("lfh_cd_mismatch.tbtheme"));
        QVERIFY(writeFile(path, badLfh));
        QVERIFY(!ThemePackage::inspectPackage(path).ok);
    }

    // Overlapping payload byte ranges (two CD entries point to the same LFH offset).
    {
        QByteArray overlap = buildZip({
            {QByteArrayLiteral("theme.json"), manifest},
            {QByteArrayLiteral("override.qss"), QByteArrayLiteral("QWidget {}")},
        });
        // Find second central directory header and point its localHeaderOffset (at +42) to 0.
        const qsizetype firstCd = overlap.indexOf(QByteArray("\x50\x4b\x01\x02", 4));
        const qsizetype secondCd = overlap.indexOf(QByteArray("\x50\x4b\x01\x02", 4), firstCd + 4);
        QVERIFY(firstCd > 0 && secondCd > firstCd);
        overlap[secondCd + 42] = 0;
        overlap[secondCd + 43] = 0;
        overlap[secondCd + 44] = 0;
        overlap[secondCd + 45] = 0;
        const QString path = tmp.filePath(QStringLiteral("overlap.tbtheme"));
        QVERIFY(writeFile(path, overlap));
        QVERIFY(!ThemePackage::inspectPackage(path).ok);
    }
}

void TestTheme::qssSanitizerAndTokens() {
    QString err;
    QVERIFY(ThemePackage::validateSafeQss(
        QStringLiteral("QPushButton { background: {{primary}}; border: {{border_width}}px solid {{border}}; }"), &err));
    QVERIFY(ThemePackage::validateSafeQss(
        QStringLiteral("QLabel { image: url(:/icons/check.png); }"), &err));
    // Comments containing URLs are stripped before scanning and should not false-positive.
    QVERIFY(ThemePackage::validateSafeQss(
        QStringLiteral("/* https://example.com/docs */ QLabel { color: {{text_primary}}; }"), &err));

    const QStringList blocked = {
        QStringLiteral("QLabel { image: url(\"assets/bg.png\"); }"),
        QStringLiteral("QWidget { border-image: url(https://evil.com/a.png); }"),
        QStringLiteral("QWidget { border-image: url( ' HTTP://evil.com/a.png ' ); }"),
        QStringLiteral("QWidget { background: url(ftp://evil.com/a.png); }"),
        QStringLiteral("QWidget { background: url(file:///C:/Windows/win.ini); }"),
        QStringLiteral("QWidget { background: url(data:image/png;base64,AAAA); }"),
        QStringLiteral("QWidget { background: url(\\\\server\\share\\x.png); }"),
        QStringLiteral("QWidget { border-image: \\75rl(x.png); }"),
        QStringLiteral("QLineEdit { lineedit-password-character: 42; }"),
        QStringLiteral("@import \"other.qss\";"),
        QStringLiteral("@/*bypass*/import 'other.qss';"),
        QStringLiteral("QWidget { background: url(../secret.png); }"),
        QStringLiteral("QWidget { /* unclosed comment"),
    };
    for (const QString& qss : blocked) {
        QVERIFY2(!ThemePackage::validateSafeQss(qss, &err), qPrintable(QStringLiteral("Should block: %1").arg(qss)));
    }

    const ThemePalette p = ThemePalette::classicLight();
    ThemeMetrics metrics;
    metrics.radiusSm = 3;
    metrics.radiusMd = 7;
    metrics.radiusLg = 11;
    metrics.borderWidth = 2;

    const QString resolved = ThemePackage::resolveQssTokens(
        QStringLiteral("QFrame { color: {{primary}}; border-radius: {{radius_md}}px; "
                       "border-width: {{border_width}}px; background: {{shell_bg}}; "
                       "image: url(https://evil.com/x.png); }"),
        p, metrics);
    QVERIFY(resolved.contains(p.primary.name(QColor::HexRgb).toUpper()));
    QVERIFY(resolved.contains(p.shellBg.name(QColor::HexRgb).toUpper()));
    QVERIFY(resolved.contains(QStringLiteral("border-radius: 7px")));
    QVERIFY(resolved.contains(QStringLiteral("border-width: 2px")));
    QVERIFY(!resolved.contains(QStringLiteral("evil.com")));
    QVERIFY(resolved.contains(QStringLiteral("image: none")));
}

void TestTheme::managerLifecycleAndPreview() {
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    const QString userDir = tmp.filePath(QStringLiteral("themes"));
    ThemeManager mgr(userDir);
    QVERIFY(mgr.findTheme(QStringLiteral("classic")).has_value());
    QCOMPARE(mgr.activeThemeId(), QStringLiteral("classic"));
    QVERIFY(mgr.activeTheme().builtIn);

    // Refuse overwriting or deleting built-in Classic.
    QString err;
    ThemeManifest badOverwrite = ThemeManifest::builtinClassic();
    badOverwrite.builtIn = false;
    QVERIFY(!mgr.saveUserTheme(badOverwrite, &err));
    QVERIFY(!mgr.deleteUserTheme(QStringLiteral("classic"), &err));

    // Clone Classic into a user theme.
    const auto cloned = mgr.cloneTheme(QStringLiteral("classic"), QStringLiteral("my-theme"),
                                       QStringLiteral("My Theme"), &err);
    QVERIFY2(cloned.has_value(), qPrintable(err));
    QVERIFY(!cloned->builtIn);
    QCOMPARE(cloned->localizedName(QStringLiteral("en")), QStringLiteral("My Theme"));
    QVERIFY(!mgr.cloneTheme(QStringLiteral("classic"), QStringLiteral("my-theme"), QStringLiteral("Dup"), &err).has_value());

    // Update with safe override QSS and an explicit custom accent preset.
    ThemeManifest updated = *cloned;
    updated.accents.append(ThemeAccentPreset{
        QStringLiteral("violet"), QStringLiteral("Violet"),
        QColor(0x6A, 0x4C, 0xD4), QColor(0x55, 0x39, 0xB8),
        QColor(0x7B, 0x5E, 0xE6), QColor(0x8D, 0x73, 0xF0)
    });
    updated.overrideQss = QStringLiteral("QPushButton { background: {{primary}}; }");
    QVERIFY2(mgr.saveUserTheme(updated, &err), qPrintable(err));

    QSignalSpy activeSpy(&mgr, &ThemeManager::activeThemeChanged);
    QVERIFY(mgr.setActiveTheme(QStringLiteral("my-theme"), QStringLiteral("violet")));
    QCOMPARE(mgr.activeThemeId(), QStringLiteral("my-theme"));
    QCOMPARE(mgr.activeAccentId(), QStringLiteral("violet"));
    QCOMPARE(activeSpy.count(), 1);
    QCOMPARE(mgr.effectivePalette(false).primary, QColor(0x6A, 0x4C, 0xD4));
    QVERIFY(mgr.effectiveOverrideQss(false).contains(QStringLiteral("#6A4CD4")));

    // Preview overrides activeTheme() without overwriting saved activeThemeId().
    ThemeManifest preview = ThemeManifest::builtinClassic();
    preview.id = QStringLiteral("preview-only");
    preview.builtIn = false;
    preview.overrideQss = QStringLiteral("QLabel { color: {{danger}}; }");
    mgr.setPreviewTheme(preview, QStringLiteral("rose"));
    QVERIFY(mgr.isPreviewActive());
    QCOMPARE(mgr.activeTheme().id, QStringLiteral("preview-only"));
    QCOMPARE(mgr.activeThemeId(), QStringLiteral("my-theme"));
    QCOMPARE(mgr.activeAccentId(), QStringLiteral("violet"));
    QCOMPARE(mgr.effectivePalette(false).primary, QColor(0xC2, 0x2F, 0x5C));
    QVERIFY(mgr.effectiveOverrideQss(false).contains(preview.light.danger.name(QColor::HexRgb).toUpper()));

    mgr.setPreviewTheme(std::nullopt);
    QVERIFY(!mgr.isPreviewActive());
    QCOMPARE(mgr.activeTheme().id, QStringLiteral("my-theme"));
    QCOMPARE(mgr.effectivePalette(false).primary, QColor(0x6A, 0x4C, 0xD4));

    // setActiveAccent rejects unknown accent ids.
    QVERIFY(!mgr.setActiveAccent(QStringLiteral("does-not-exist")));
    QCOMPARE(mgr.activeAccentId(), QStringLiteral("violet"));

    // Export and re-import under a fresh ThemeManager.
    const QString pkgPath = tmp.filePath(QStringLiteral("my-theme.tbtheme"));
    QVERIFY2(mgr.exportTheme(QStringLiteral("my-theme"), pkgPath, &err), qPrintable(err));

    QTemporaryDir tmp2;
    QVERIFY(tmp2.isValid());
    ThemeManager mgr2(tmp2.filePath(QStringLiteral("themes2")));
    const auto imported = mgr2.importPackage(pkgPath, &err);
    QVERIFY2(imported.has_value(), qPrintable(err));
    QCOMPARE(imported->id, QStringLiteral("my-theme"));
    QCOMPARE(imported->overrideQss, updated.overrideQss);

    // Refuse importing a package colliding with built-in Classic.
    const QString classicPkg = tmp.filePath(QStringLiteral("classic.tbtheme"));
    QVERIFY2(ThemePackage::exportPackage(ThemeManifest::builtinClassic(), classicPkg, &err), qPrintable(err));
    QVERIFY(!mgr2.importPackage(classicPkg, &err).has_value());

    // Delete active user theme -> falls back to classic.
    QVERIFY2(mgr.deleteUserTheme(QStringLiteral("my-theme"), &err), qPrintable(err));
    QCOMPARE(mgr.activeThemeId(), QStringLiteral("classic"));
    QVERIFY(!mgr.findTheme(QStringLiteral("my-theme")).has_value());
}

void TestTheme::officialThemesWcagGate() {
    QStringList themeFiles;
    QDirIterator it(QStringLiteral(":/themes"), QStringList{QStringLiteral("*.json")}, QDir::Files,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        themeFiles.append(it.next());
    }
    themeFiles.sort();
    QCOMPARE(themeFiles.size(), 5);

    auto checkContrast = [](const QString& label, const QColor& fg, const QColor& bg, double minRatio) {
        const double ratio = ThemeColorMath::contrastRatio(fg, bg);
        QVERIFY2(ratio >= minRatio,
                 qPrintable(QStringLiteral("%1: %2 on %3 = %4 (min %5)")
                                .arg(label, fg.name(QColor::HexRgb).toUpper(),
                                     bg.name(QColor::HexRgb).toUpper(),
                                     QString::number(ratio, 'f', 2),
                                     QString::number(minRatio, 'f', 2))));
    };

    for (const QString& path : themeFiles) {
        QFile f(path);
        QVERIFY2(f.open(QIODevice::ReadOnly), qPrintable(path));
        QJsonParseError parseErr{};
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &parseErr);
        QVERIFY2(parseErr.error == QJsonParseError::NoError && doc.isObject(), qPrintable(path));
        QString err;
        const auto manifest = ThemeManifest::fromJson(doc.object(), &err);
        QVERIFY2(manifest.has_value(), qPrintable(path + ": " + err));

        for (const bool dark : {false, true}) {
            const QString mode = dark ? QStringLiteral("dark") : QStringLiteral("light");
            const QString prefix = manifest->id + QStringLiteral("/") + mode;
            const ThemePalette p = manifest->palette(dark);
            checkContrast(prefix + " text_primary/surface", p.textPrimary, p.surfaceBg, 4.5);
            checkContrast(prefix + " text_primary/canvas", p.textPrimary, p.canvasBg, 4.5);
            checkContrast(prefix + " text_secondary/surface", p.textSecondary, p.surfaceBg, 4.5);
            checkContrast(prefix + " text_secondary/canvas", p.textSecondary, p.canvasBg, 4.5);
            checkContrast(prefix + " text_muted/surface", p.textMuted, p.surfaceBg, 4.5);
            checkContrast(prefix + " text_muted/canvas", p.textMuted, p.canvasBg, 4.5);
            checkContrast(prefix + " primary/surface", p.primary, p.surfaceBg, 4.5);
            checkContrast(prefix + " primary/canvas", p.primary, p.canvasBg, 4.5);
            checkContrast(prefix + " primary_text/primary", p.primaryText, p.primary, 4.5);
            checkContrast(prefix + " primary_text/primary_hover", p.primaryText, p.primaryHover, 4.5);
            checkContrast(prefix + " primary_tint_text/primary_tint", p.primaryTintText, p.primaryTint, 4.5);
            checkContrast(prefix + " success/surface", p.success, p.surfaceBg, 4.5);
            checkContrast(prefix + " danger/surface", p.danger, p.surfaceBg, 4.5);
            checkContrast(prefix + " warning/surface", p.warning, p.surfaceBg, 4.5);

            for (const auto& accent : manifest->accents) {
                const QString ap = prefix + QStringLiteral("/accent:") + accent.id;
                const ThemePalette ep = manifest->effectivePalette(dark, accent.id);
                checkContrast(ap + " primary_text/primary", ep.primaryText, ep.primary, 4.5);
                checkContrast(ap + " primary_text/primary_hover", ep.primaryText, ep.primaryHover, 4.5);
                checkContrast(ap + " primary_tint_text/primary_tint", ep.primaryTintText, ep.primaryTint, 4.5);
            }
        }
    }
}

QTEST_GUILESS_MAIN(TestTheme)
#include "TestTheme.moc"
