/*
  Q Light Controller Plus
  mmvisualcatalog.h

  The "Music Mode Visual Options Catalog v1.1" as data: every visual option
  with the parts of a song, the energy and the information it needs, the pools
  per section and genre, the recipes of the looks, and the rules that choose
  between them. Section numbers in the comments refer to the catalog.

  Licensed under the Apache License, Version 2.0
*/

#ifndef MMVISUALCATALOG_H
#define MMVISUALCATALOG_H

#include <QList>
#include <QString>
#include <QVector>

#include "mmvisual.h"

namespace MusicMode
{

/** Categories in the order of section 20. */
enum OptionCategory
{
    CatScene = 0, CatHook, CatCamera, CatEffect, CatTransition, CatComposition, CatTreatment, CatBinding,
    CatDistribution, CatText, CatLook, OptionCategoryCount
};

/** Parts of a song as the catalog tells them apart (0). */
enum CatalogPart
{
    CPartSilence = 0, CPartIntro, CPartVerse, CPartPreChorus, CPartBuildA, CPartBuildB, CPartBuildC, CPartDrop, CPartChorus,
    CPartGroove, CPartBreakdown, CPartBridge, CPartSolo, CPartOutro, CPartUnknown, CatalogPartCount
};
QString catalogPartName(int part);

/** What the software knows (1). */
enum InfoCode
{
    InfoCLK = 0, InfoPHR, InfoBND, InfoONS, InfoNRG, InfoSEC, InfoEVT, InfoWAV, InfoCUE, InfoKEY, InfoSTM, InfoSON,
    InfoHKS, InfoPAT, InfoROL, InfoCHR, InfoVOC, InfoGEN, InfoMET, InfoART, InfoLYR, InfoWRD, InfoANN, InfoMIX,
    InfoDFX, InfoXFD, InfoLFB, InfoPIX, InfoPAL, InfoPOS, InfoATM, InfoOPS, InfoREQ, InfoARC, InfoVEN, InfoCodeCount
};
typedef quint64 InfoMask;
inline InfoMask infoBit(int code) { return quint64(1) << code; }
QString infoNames(InfoMask mask);

enum OptionFlag { FlagPattern = 1, FlagMotion = 2, FlagFlash = 4, FlagBright = 8, FlagBudget = 16 };

struct VisualOption
{
    QString id;
    int index = -1;             //!< value of the enum of its category
    int priority = 1;           //!< 1..3 (19)
    quint32 parts = 0;          //!< mask of CatalogPart
    int from = 0, to = 5;       //!< energy bands
    InfoMask needs = 0;         //!< all of them
    InfoMask needsAny = 0;      //!< or at least one of these
    InfoMask likes = 0;         //!< shows more with these (2.2, 6)
    // character, -1..1; 0 = says nothing
    double driving = 0, warm = 0, angular = 0, digital = 0, bright = 0;
    int flags = 0;
    quint32 genres = 0;         //!< named in the row of the option
    int variants = 1;
    int yearFrom = 0, yearTo = 0;   //!< era the option belongs to (3)
};

/** Everything the choice looks at (2). */
struct ChoiceContext
{
    int part = CPartUnknown;
    int band = 2;
    InfoMask known = 0;
    int genre = GenreUniversal;
    double arousal = 0.5, valence = 0.5, warmth = 0.5, aggressiveness = 0.3;
    int year = 0;
    bool safe = false;
    int venue = VenueClub;
    int coupling = CoupleUnison;
    SceneMask allowed = ~SceneMask(0);
    QList<int> recent;          //!< of this category, in the last tracks
    quint32 seed = 0;
    bool anyPart = false;       //!< a look brings its own options, wherever it is used

    /** How electronic the genre sounds, -1..1. */
    double digital() const;
};

/** What a look does with the picture (14). Empty lists leave the choice free. */
struct LookRecipe
{
    QVector<int> scenes, cameras, effects, treatments, compositions, bindings, distributions, transitions;
    double aplFactor = 1.0;
    bool calm = false;          //!< no hits, no cuts
};

class VisualCatalog
{
public:
    static const VisualCatalog &instance();

    const QVector<VisualOption> &options(int category) const { return m_options[category]; }
    const VisualOption &option(int category, int index) const;
    int find(int category, const QString &id) const;

    const QVector<int> &partPool(int part, int category) const { return m_parts[part][category]; }
    const QVector<int> &genrePool(int genre, int category) const { return m_genres[genre][category]; }
    bool avoided(int genre, int category, int index) const { return m_avoid[genre][category].contains(index); }
    const LookRecipe &recipe(int look) const { return m_recipes[look]; }

    /** Section 2.1. */
    bool fits(int category, int index, const ChoiceContext &c) const;
    /** Section 2.2, from strong to weak. */
    double score(int category, int index, const ChoiceContext &c) const;
    /** The best one of \a from (empty: all of the category), ties by the seed. -1 = nothing fits. */
    int choose(int category, const ChoiceContext &c, const QVector<int> &from = QVector<int>()) const;

    /** Worlds with depth: they have a real camera (6). */
    static bool hasDepth(int family);
    /** Names that no table knows, for the tests. */
    const QStringList &unknown() const { return m_unknown; }

private:
    VisualCatalog();
    QVector<int> parse(int category, const char *names);

    QVector<VisualOption> m_options[OptionCategoryCount];
    QVector<int> m_parts[CatalogPartCount][OptionCategoryCount];
    QVector<int> m_genres[GenreCount][OptionCategoryCount];
    QVector<int> m_avoid[GenreCount][OptionCategoryCount];
    LookRecipe m_recipes[VisualLookCount];
    QStringList m_unknown;
};

} // namespace MusicMode

#endif // MMVISUALCATALOG_H
