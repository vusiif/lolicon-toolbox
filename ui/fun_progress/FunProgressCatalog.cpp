#include "FunProgressCatalog.h"

#include <QCoreApplication>
#include <QRandomGenerator>

namespace ui {

const QList<FunProgressInfo>& allFunProgressStyles()
{
    static const QList<FunProgressInfo> kStyles = {
        {1, QStringLiteral("square"), QT_TRANSLATE_NOOP("FunProgress", "2D Square Inflation"),
         QT_TRANSLATE_NOOP("FunProgress", "Hits 100%, then grows upward into a full square."),
         "", FunProgressCategory::ClassicGag, false, true},
        {2, QStringLiteral("breakout"), QT_TRANSLATE_NOOP("FunProgress", "Border Breakout"),
         QT_TRANSLATE_NOOP("FunProgress", "Smashes the right border, wraps around, and slams back in."),
         "", FunProgressCategory::ClassicGag, true, false},
        {3, QStringLiteral("hijack"), QT_TRANSLATE_NOOP("FunProgress", "Button Heist"),
         QT_TRANSLATE_NOOP("FunProgress", "Stalls at 38%, grabs the Replay button, and eats it as fuel."),
         QT_TRANSLATE_NOOP("FunProgress", "Click track"), FunProgressCategory::FourthWall, false, true},
        {4, QStringLiteral("cube3d"), QT_TRANSLATE_NOOP("FunProgress", "3D Cube Unfold"),
         QT_TRANSLATE_NOOP("FunProgress", "Unfolds a flat bar into a rotating 12-edge 3D cube."),
         "", FunProgressCategory::Optical, false, true},
        {5, QStringLiteral("shadow"), QT_TRANSLATE_NOOP("FunProgress", "Shadow Fuel"),
         QT_TRANSLATE_NOOP("FunProgress", "Peels off the card shadow, stomps it into shards, and burns it."),
         "", FunProgressCategory::Meta, false, true},
        {6, QStringLiteral("ring"), QT_TRANSLATE_NOOP("FunProgress", "Centrifugal Spinner"),
         QT_TRANSLATE_NOOP("FunProgress", "Spins so fast the arc flings off and bounces to the floor."),
         QT_TRANSLATE_NOOP("FunProgress", "Click to snap back"), FunProgressCategory::Meta, false, true},
        {7, QStringLiteral("tunnel"), QT_TRANSLATE_NOOP("FunProgress", "Infinite Zoom Tunnel"),
         QT_TRANSLATE_NOOP("FunProgress", "Alternating inverted LOADING frames zoom endlessly toward you."),
         "", FunProgressCategory::Optical, true, false},
        {8, QStringLiteral("copypaste"), QT_TRANSLATE_NOOP("FunProgress", "Copy-Paste Assembly"),
         QT_TRANSLATE_NOOP("FunProgress", "Ctrl+C/V pastes crooked 20% chunks until Plain Text fixes it."),
         "", FunProgressCategory::Meta, true, false},
        {9, QStringLiteral("balloon"), QT_TRANSLATE_NOOP("FunProgress", "Over-Inflation Burst"),
         QT_TRANSLATE_NOOP("FunProgress", "Keeps pumping past 100% until it explodes at 320%."),
         QT_TRANSLATE_NOOP("FunProgress", "Click to pump"), FunProgressCategory::Physics, false, true},
        {10, QStringLiteral("cssload"), QT_TRANSLATE_NOOP("FunProgress", "Self-Loading Stylesheet"),
         QT_TRANSLATE_NOOP("FunProgress", "Unlocks fonts, color, layout, and borders—then 404s border.css."),
         "", FunProgressCategory::Meta, false, true},
        {11, QStringLiteral("boss"), QT_TRANSLATE_NOOP("FunProgress", "Three-Phase Boss Bar"),
         QT_TRANSLATE_NOOP("FunProgress", "Phase I is just a warm-up; click to slash through Phase II & III."),
         QT_TRANSLATE_NOOP("FunProgress", "Click to slash"), FunProgressCategory::Arcade, true, true},
        {12, QStringLiteral("giant"), QT_TRANSLATE_NOOP("FunProgress", "Runaway Scale Bar"),
         QT_TRANSLATE_NOOP("FunProgress", "Inflates out of control and shoves its own labels off-screen."),
         "", FunProgressCategory::Optical, true, false},
        {13, QStringLiteral("carry1"), QT_TRANSLATE_NOOP("FunProgress", "Dropped Carry Digit"),
         QT_TRANSLATE_NOOP("FunProgress", "Carrying 99% to 100% knocks the '1' clean off the display."),
         QT_TRANSLATE_NOOP("FunProgress", "Click to reattach"), FunProgressCategory::Meta, false, true},
        {14, QStringLiteral("scope"), QT_TRANSLATE_NOOP("FunProgress", "Scope Creep"),
         QT_TRANSLATE_NOOP("FunProgress", "Every time it hits 95%, another tiny requirement moves the finish line."),
         QT_TRANSLATE_NOOP("FunProgress", "Click +Scope"), FunProgressCategory::Workplace, true, true},
        {15, QStringLiteral("letters"), QT_TRANSLATE_NOOP("FunProgress", "Title Harvest"),
         QT_TRANSLATE_NOOP("FunProgress", "Title letters sprout legs and jump into the track as progress tiles."),
         "", FunProgressCategory::Meta, false, true},
        {16, QStringLiteral("keepyuppy"), QT_TRANSLATE_NOOP("FunProgress", "Percentage Keepy-Uppy"),
         QT_TRANSLATE_NOOP("FunProgress", "Kicks the % badge airborne and juggles scrambled numbers."),
         QT_TRANSLATE_NOOP("FunProgress", "Click % badge"), FunProgressCategory::FourthWall, false, true},
        {17, QStringLiteral("typing"), QT_TRANSLATE_NOOP("FunProgress", "Manual Block Typing"),
         QT_TRANSLATE_NOOP("FunProgress", "Types progress blocks by hand, makes typos, and mashes Backspace."),
         "", FunProgressCategory::Meta, true, false},
        {18, QStringLiteral("zeno"), QT_TRANSLATE_NOOP("FunProgress", "Zeno's Paradox"),
         QT_TRANSLATE_NOOP("FunProgress", "Approaches 99.9999% with microscope precision, then overflows to 0%."),
         "", FunProgressCategory::ClassicGag, true, false},
        {19, QStringLiteral("layers3d"), QT_TRANSLATE_NOOP("FunProgress", "Exploded 3D Layers"),
         QT_TRANSLATE_NOOP("FunProgress", "Separates track, fill, and label in 3D until the fill escapes."),
         QT_TRANSLATE_NOOP("FunProgress", "Drag to orbit"), FunProgressCategory::Meta, false, true},
        {20, QStringLiteral("approval"), QT_TRANSLATE_NOOP("FunProgress", "Five-Dept Approval"),
         QT_TRANSLATE_NOOP("FunProgress", "Bounces across five departments only to get rejected by the boss."),
         QT_TRANSLATE_NOOP("FunProgress", "Urge boss"), FunProgressCategory::Workplace, true, false},
        {21, QStringLiteral("dots"), QT_TRANSLATE_NOOP("FunProgress", "Sleepy Bouncing Dots"),
         QT_TRANSLATE_NOOP("FunProgress", "Dot #3 falls asleep mid-wave and gets headbutted off-screen."),
         QT_TRANSLATE_NOOP("FunProgress", "Poke dots"), FunProgressCategory::Meta, true, false},
        {22, QStringLiteral("gravity"), QT_TRANSLATE_NOOP("FunProgress", "Gravity Tilt Leak"),
         QT_TRANSLATE_NOOP("FunProgress", "Gets too heavy, tilts sideways, and drains right back to zero."),
         "", FunProgressCategory::ClassicGag, true, false},
        {23, QStringLiteral("boil"), QT_TRANSLATE_NOOP("FunProgress", "Thermal Boil-Off"),
         QT_TRANSLATE_NOOP("FunProgress", "Overheats and evaporates unless you hold Cool or fan the mouse."),
         QT_TRANSLATE_NOOP("FunProgress", "Hold Cool / Fan"), FunProgressCategory::Physics, false, true},
        {24, QStringLiteral("brickbreaker"), QT_TRANSLATE_NOOP("FunProgress", "Brick-Breaker Wrecker"),
         QT_TRANSLATE_NOOP("FunProgress", "Loads 20 progress bricks, then spawns a ball to smash them all."),
         QT_TRANSLATE_NOOP("FunProgress", "Move paddle / +Ball"), FunProgressCategory::Arcade, false, true},
        {25, QStringLiteral("honest"), QT_TRANSLATE_NOOP("FunProgress", "Brutally Honest Bar"),
         QT_TRANSLATE_NOOP("FunProgress", "Admits 92% was a lie, rewinds to 47%, and slaps on a Done sticker."),
         "", FunProgressCategory::ClassicGag, true, false},
        {26, QStringLiteral("shrink"), QT_TRANSLATE_NOOP("FunProgress", "Track Shrink Cheat"),
         QT_TRANSLATE_NOOP("FunProgress", "Stuck at 26%, so a cursor drags the finish line left to fake 100%."),
         QT_TRANSLATE_NOOP("FunProgress", "Drag right handle"), FunProgressCategory::FourthWall, true, false},
        {27, QStringLiteral("snake"), QT_TRANSLATE_NOOP("FunProgress", "Four-Edge Snake"),
         QT_TRANSLATE_NOOP("FunProgress", "Turns every corner of its frame until it boxes itself in 360°."),
         "", FunProgressCategory::ClassicGag, true, false},
        {28, QStringLiteral("magnet"), QT_TRANSLATE_NOOP("FunProgress", "Like-Pole Repulsion"),
         QT_TRANSLATE_NOOP("FunProgress", "N-pole repels N-pole until the finish magnet flips to S in exasperation."),
         QT_TRANSLATE_NOOP("FunProgress", "Drag / Flip pole"), FunProgressCategory::Physics, true, false},
        {29, QStringLiteral("coffee"), QT_TRANSLATE_NOOP("FunProgress", "Coffee Life-Support"),
         QT_TRANSLATE_NOOP("FunProgress", "Regresses when caffeine runs dry; click to pour iced Americano."),
         QT_TRANSLATE_NOOP("FunProgress", "Pour coffee"), FunProgressCategory::Workplace, true, false},
        {30, QStringLiteral("slot"), QT_TRANSLATE_NOOP("FunProgress", "777 Slot Progress"),
         QT_TRANSLATE_NOOP("FunProgress", "Spins 99×0, 98‰, -42% debt, and 99+1 jackpot with 5-pull pity."),
         QT_TRANSLATE_NOOP("FunProgress", "Pull lever"), FunProgressCategory::Arcade, false, true},
        {31, QStringLiteral("shy"), QT_TRANSLATE_NOOP("FunProgress", "Stage-Fright Bar"),
         QT_TRANSLATE_NOOP("FunProgress", "Shrinks away whenever you hover or click; sneaks forward unobserved."),
         QT_TRANSLATE_NOOP("FunProgress", "Hover / Click"), FunProgressCategory::ClassicGag, true, false},
        {32, QStringLiteral("nested"), QT_TRANSLATE_NOOP("FunProgress", "Recursive Loader Stack"),
         QT_TRANSLATE_NOOP("FunProgress", "Spawns a loader for the loader's loader four levels deep."),
         "", FunProgressCategory::ClassicGag, true, false},
    };
    return kStyles;
}

const FunProgressInfo* findFunProgressStyle(const QString& id)
{
    const auto& list = allFunProgressStyles();
    for (const auto& info : list) {
        if (info.id == id) return &info;
    }
    return nullptr;
}

QString localizedFunProgressName(const FunProgressInfo& info)
{
    return QCoreApplication::translate("FunProgress", info.name);
}

QString localizedFunProgressSubtitle(const FunProgressInfo& info)
{
    return QCoreApplication::translate("FunProgress", info.subtitle);
}

QString localizedFunProgressHint(const FunProgressInfo& info)
{
    if (!info.interactionHint || !info.interactionHint[0]) return {};
    return QCoreApplication::translate("FunProgress", info.interactionHint);
}

QString localizedFunCategoryName(const FunProgressCategory category)
{
    switch (category) {
    case FunProgressCategory::ClassicGag: return QCoreApplication::translate("FunProgress", "Classic Gag");
    case FunProgressCategory::Physics: return QCoreApplication::translate("FunProgress", "Physics");
    case FunProgressCategory::FourthWall: return QCoreApplication::translate("FunProgress", "Fourth Wall");
    case FunProgressCategory::Workplace: return QCoreApplication::translate("FunProgress", "Workplace");
    case FunProgressCategory::Arcade: return QCoreApplication::translate("FunProgress", "Arcade");
    case FunProgressCategory::Meta: return QCoreApplication::translate("FunProgress", "Meta UI");
    case FunProgressCategory::Optical: return QCoreApplication::translate("FunProgress", "Optical");
    }
    return {};
}

QString pickRandomFunProgressStyleId(const bool compactOnly, const QString& excludeId)
{
    const auto& all = allFunProgressStyles();
    QList<QString> pool;
    pool.reserve(all.size());
    for (const auto& info : all) {
        if (compactOnly && !info.compactFriendly) continue;
        if (!excludeId.isEmpty() && info.id == excludeId) continue;
        pool.append(info.id);
    }
    if (pool.isEmpty()) {
        for (const auto& info : all) pool.append(info.id);
    }
    if (pool.isEmpty()) return QStringLiteral("zeno");
    const quint32 idx = QRandomGenerator::global()->bounded(static_cast<quint32>(pool.size()));
    return pool.at(static_cast<int>(idx));
}

std::unique_ptr<IFunProgressRenderer> createFunProgressRenderer(const QString& id)
{
    if (auto r = fun::createBaseFunRenderer(id)) return r;
    if (auto r = fun::createPhysicsFunRenderer(id)) return r;
    if (auto r = fun::createFourthWallFunRenderer(id)) return r;
    if (auto r = fun::createMetaFunRenderer(id)) return r;
    return fun::createBaseFunRenderer(QStringLiteral("zeno"));
}

} // namespace ui
