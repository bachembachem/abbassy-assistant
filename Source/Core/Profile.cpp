#include "Profile.h"

#include <algorithm>
#include <cmath>
#include <locale>
#include <sstream>

namespace afg
{
namespace
{
std::string clean (std::string s)
{
    for (auto& c : s)
        if (c == '\t' || c == '\n' || c == '\r')
            c = ' ';
    return s;
}

std::string joinFloats (const BandArray& a)
{
    std::ostringstream o;
    o.imbue (std::locale::classic());
    o.precision (7);
    for (size_t i = 0; i < a.size(); ++i)
        o << (i ? "," : "") << a[i];
    return o.str();
}

bool parseFloats (const std::string& s, BandArray& out)
{
    std::istringstream in (s);
    in.imbue (std::locale::classic());
    for (auto& v : out)
    {
        if (! (in >> v))
            return false;
        in.ignore (1, ',');
    }
    return true;
}

bool parseFloat (const std::string& s, float& v)
{
    std::istringstream in (s);
    in.imbue (std::locale::classic());
    return static_cast<bool> (in >> v);
}

std::vector<std::string> split (const std::string& s, char sep)
{
    std::vector<std::string> parts;
    std::string cur;
    for (char c : s)
    {
        if (c == sep) { parts.push_back (cur); cur.clear(); }
        else cur += c;
    }
    parts.push_back (cur);
    return parts;
}
std::string escapeNote (const std::string& s)
{
    std::string o;
    for (char c : s)
    {
        if (c == '\\') o += "\\\\";
        else if (c == '\n') o += "\\n";
        else if (c == '\r') {}
        else if (c == '\t') o += "    ";
        else o += c;
    }
    return o;
}

std::string unescapeNote (const std::string& s)
{
    std::string o;
    for (size_t i = 0; i < s.size(); ++i)
    {
        if (s[i] == '\\' && i + 1 < s.size())
        {
            ++i;
            o += s[i] == 'n' ? '\n' : s[i];
        }
        else o += s[i];
    }
    return o;
}

// Eine Zeile für einen Song. Bei Paaren steht der Paarname vor dem Songnamen (prefix2).
std::string songLine (const char* tag, const std::string& pairName, const SongEntry& s, bool forSharing)
{
    std::ostringstream o;
    o.imbue (std::locale::classic());
    o.precision (7);
    o << tag << "\t" << clean (s.name) << "\t" << (forSharing ? std::string() : clean (s.path)) << "\t"
      << s.snap.lufs << "\t" << s.snap.lra << "\t" << s.snap.samplePeakDb << "\t" << s.snap.truePeakDb << "\t"
      << s.snap.widthPct << "\t" << s.snap.lowWidthPct << "\t" << s.snap.correlation << "\t" << s.snap.durationSec << "\t"
      << joinFloats (s.snap.bandDb) << "\t" << joinFloats (s.snap.bandWidth) << "\t" << clean (s.from) << "\t"
      << s.purpose << "\t" << s.kind << "\t" << (s.favorite ? 1 : 0) << "\t" << clean (s.tag) << "\t" << pairName << "\n";
    return o.str();
}

bool parseSongFields (const std::vector<std::string>& f, SongEntry& s, std::string* pairName)
{
    if (f.size() < 13)
        return false;
    s.name = f[1];
    s.path = f[2];
    float dur = 0;
    const bool ok = parseFloat (f[3], s.snap.lufs) && parseFloat (f[4], s.snap.lra)
                 && parseFloat (f[5], s.snap.samplePeakDb) && parseFloat (f[6], s.snap.truePeakDb)
                 && parseFloat (f[7], s.snap.widthPct) && parseFloat (f[8], s.snap.lowWidthPct)
                 && parseFloat (f[9], s.snap.correlation) && parseFloat (f[10], dur)
                 && parseFloats (f[11], s.snap.bandDb) && parseFloats (f[12], s.snap.bandWidth);
    if (! ok)
        return false;
    if (f.size() >= 14) s.from = f[13];
    float v = 0;
    if (f.size() >= 15 && parseFloat (f[14], v)) s.purpose = (int) v;
    if (f.size() >= 16 && parseFloat (f[15], v)) s.kind = (int) v;
    if (f.size() >= 17 && parseFloat (f[16], v)) s.favorite = v > 0.5f;
    if (f.size() >= 18) s.tag = f[17];
    if (pairName != nullptr && f.size() >= 19) *pairName = f[18];
    s.snap.durationSec = dur;
    s.snap.valid = true;
    return true;
}
} // namespace

float baseTolerance (int b)
{
    if (b <= 2)  return 3.5f;   // 25-40 Hz
    if (b <= 5)  return 2.5f;   // 50-80 Hz
    if (b <= 24) return 1.5f;   // 100 Hz - 6,3 kHz
    if (b <= 26) return 2.0f;   // 8-10 kHz
    return 3.0f;                // > 10 kHz
}

void Profile::recompute()
{
    if (songs.empty())
        return;

    // Welche Songs zählen wofür?
    //  - Spektrum: Songs mit Zweck "Gesamt" voll, "Beat" nur für die Bänder unter 450 Hz, "Stimme" gar nicht
    //  - Lautheit, Dynamik, Breite: bevorzugt aus Mastering-Referenzen (Zweck "Gesamt"), sonst aus allen Mix-Referenzen
    std::vector<const SongEntry*> all, beat, loud;
    for (auto& s : songs)
        if (s.purpose == PurposeAll) all.push_back (&s);
        else if (s.purpose == PurposeBeat) beat.push_back (&s);
    if (all.empty())
        all = beat, beat.clear();     // nur Beat-Songs vorhanden: dann gelten sie ganz
    if (all.empty())
        for (auto& s : songs) all.push_back (&s);   // nur Stimmen-Referenzen: Notlösung, damit nichts leer bleibt
    for (auto* s : all)
        if (s->kind == KindMaster) loud.push_back (s);
    if (loud.empty())
        loud = all;

    constexpr int kBeatBandsEnd = 12;   // bis 400 Hz
    for (int b = 0; b < kNumBands; ++b)
    {
        const auto i = (size_t) b;
        std::vector<const SongEntry*> use = all;
        if (b <= kBeatBandsEnd)
            use.insert (use.end(), beat.begin(), beat.end());
        const auto n = (float) use.size();
        double mean = 0.0, wmean = 0.0;
        for (auto* s : use)
        {
            mean += normalisedBands (s->snap.bandDb)[i];
            wmean += s->snap.bandWidth[i];
        }
        mean /= n; wmean /= n;
        double var = 0.0;
        for (auto* s : use)
        {
            const double d = normalisedBands (s->snap.bandDb)[i] - mean;
            var += d * d;
        }
        bandMean[i] = (float) mean;
        bandStd[i] = use.size() > 1 ? (float) std::sqrt (var / (n - 1.0f)) : 0.0f;
        widthBandMean[i] = (float) wmean;
    }

    const auto n = (float) loud.size();
    double l = 0, r = 0, p = 0, t = 0, w = 0, lw = 0;
    for (auto* s : loud)
    {
        l += s->snap.lufs; r += s->snap.lra; p += s->snap.plr(); t += s->snap.truePeakDb;
        w += s->snap.widthPct; lw += s->snap.lowWidthPct;
    }
    lufsMean = (float) (l / n); lraMean = (float) (r / n); plrMean = (float) (p / n);
    tpMean = (float) (t / n); widthMean = (float) (w / n); lowWidthMean = (float) (lw / n);
}

bool Profile::effectiveRole (int role, RoleStat& out) const
{
    const RoleStat* base = findRole (role);
    float plr = 0, lra = 0;
    BandArray norm = makeBandArray (0.0f);
    int n = 0;
    for (auto& i : instruments)
        if (i.role == role)
        {
            plr += i.plr; lra += i.lra;
            for (size_t k = 0; k < norm.size(); ++k) norm[k] += i.norm[k];
            ++n;
        }
    if (n == 0)
    {
        if (base == nullptr)
            return false;
        out = *base;
        return true;
    }
    out = base != nullptr ? *base : RoleStat{};
    out.role = role;
    out.count = std::max (out.count, n);
    out.plr = plr / (float) n;
    out.lra = lra / (float) n;
    for (size_t k = 0; k < norm.size(); ++k)
        out.norm[k] = norm[k] / (float) n;
    return true;
}

namespace
{
int groupOfBand (int b)
{
    return b <= 6 ? 0 : b <= 12 ? 1 : b <= 19 ? 2 : 3;
}
}

PairLearning Profile::pairLearning() const
{
    PairLearning pl;
    int n = 0;
    for (auto& p : pairs)
    {
        if (! p.before.snap.valid || ! p.after.snap.valid)
            continue;
        ++n;
        pl.dLufs += p.after.snap.lufs - p.before.snap.lufs;
        pl.dTruePeak += p.after.snap.truePeakDb - p.before.snap.truePeakDb;
        pl.dPlr += p.after.snap.plr() - p.before.snap.plr();
        pl.dWidth += p.after.snap.widthPct - p.before.snap.widthPct;
        pl.dLowWidth += p.after.snap.lowWidthPct - p.before.snap.lowWidthPct;
        const auto na = normalisedBands (p.after.snap.bandDb), nb = normalisedBands (p.before.snap.bandDb);
        for (size_t i = 0; i < na.size(); ++i)
            pl.dNorm[i] += na[i] - nb[i];
    }
    pl.count = n;
    if (n == 0)
        return pl;
    const float f = 1.0f / (float) n;
    pl.dLufs *= f; pl.dTruePeak *= f; pl.dPlr *= f; pl.dWidth *= f; pl.dLowWidth *= f;
    int cnt[4] = { 0, 0, 0, 0 };
    for (size_t i = 0; i < pl.dNorm.size(); ++i)
    {
        pl.dNorm[i] *= f;
        const int g = groupOfBand ((int) i);
        pl.dGroup[g] += pl.dNorm[i];
        ++cnt[g];
    }
    for (int g = 0; g < 4; ++g)
        if (cnt[g] > 0)
            pl.dGroup[g] /= (float) cnt[g];
    return pl;
}

bool Profile::hasVoiceReference() const
{
    for (auto& s : songs)
        if (s.purpose == PurposeVoice)
            return true;
    return false;
}

BandArray Profile::voiceNorm() const
{
    BandArray sum = makeBandArray (0.0f);
    int n = 0;
    for (auto& s : songs)
        if (s.purpose == PurposeVoice)
        {
            const auto nb = normalisedBands (s.snap.bandDb);
            for (size_t i = 0; i < sum.size(); ++i) sum[i] += nb[i];
            ++n;
        }
    if (n > 0)
        for (auto& v : sum) v /= (float) n;
    return sum;
}

const SongEntry* Profile::voiceReference() const
{
    for (auto& s : songs)
        if (s.purpose == PurposeVoice)
            return &s;
    return nullptr;
}

void Profile::addRoleSample (const RoleStat& s)
{
    for (auto& r : roleStats)
        if (r.role == s.role)
        {
            const float n = (float) r.count, w = (float) std::max (1, s.count);
            r.relLevelDb = (r.relLevelDb * n + s.relLevelDb * w) / (n + w);
            r.plr = (r.plr * n + s.plr * w) / (n + w);
            r.lra = (r.lra * n + s.lra * w) / (n + w);
            for (size_t i = 0; i < r.norm.size(); ++i)
                r.norm[i] = (r.norm[i] * n + s.norm[i] * w) / (n + w);
            r.count += (int) w;
            return;
        }
    roleStats.push_back (s);
    roleStats.back().count = std::max (1, s.count);
}

const RoleStat* Profile::findRole (int role) const
{
    for (auto& r : roleStats)
        if (r.role == role)
            return &r;
    return nullptr;
}

std::string Profile::titleList() const
{
    std::string out = name + "\n";
    if (! author.empty())
        out += "von " + author + "\n";
    out += "\n";
    int i = 1;
    for (auto& s : songs)
        out += std::to_string (i++) + ". " + s.name + "\n";
    return out;
}

std::string Profile::serialise (bool forSharing) const
{
    std::ostringstream o;
    o.imbue (std::locale::classic());
    o.precision (7);
    o << "AFGPROFILE 1\n";
    o << "name\t" << clean (name) << "\n";
    if (! author.empty()) o << "author\t" << clean (author) << "\n";
    if (! description.empty()) o << "desc\t" << clean (description) << "\n";
    if (! note.empty()) o << "note\t" << escapeNote (note) << "\n";
    o << "boost\t" << joinFloats (userTolBoost) << "\n";
    for (auto& s : songs)
        o << songLine ("song", "", s, forSharing);
    for (auto& p : pairs)
    {
        o << songLine ("pairbefore", clean (p.name), p.before, forSharing);
        o << songLine ("pairafter", clean (p.name), p.after, forSharing);
    }
    for (auto& r : roleStats)
        o << "role\t" << r.role << "\t" << r.count << "\t" << r.relLevelDb << "\t" << r.plr << "\t" << r.lra << "\t" << joinFloats (r.norm) << "\n";
    for (auto& i : instruments)
        o << "inst\t" << i.role << "\t" << clean (i.name) << "\t" << (forSharing ? std::string() : clean (i.path)) << "\t"
          << i.plr << "\t" << i.lra << "\t" << joinFloats (i.norm) << "\n";
    return o.str();
}

bool Profile::parse (const std::string& text, Profile& out)
{
    std::istringstream in (text);
    std::string line;
    if (! std::getline (in, line) || line.rfind ("AFGPROFILE", 0) != 0)
        return false;

    Profile p;
    p.name.clear();
    while (std::getline (in, line))
    {
        if (! line.empty() && line.back() == '\r')
            line.pop_back();
        const auto f = split (line, '\t');
        if (f.empty())
            continue;

        if (f[0] == "name" && f.size() >= 2)
            p.name = f[1];
        else if (f[0] == "author" && f.size() >= 2)
            p.author = f[1];
        else if (f[0] == "desc" && f.size() >= 2)
            p.description = f[1];
        else if (f[0] == "boost" && f.size() >= 2)
            parseFloats (f[1], p.userTolBoost);
        else if (f[0] == "role" && f.size() >= 7)
        {
            RoleStat r;
            float roleId = 0, cnt = 0;
            if (parseFloat (f[1], roleId) && parseFloat (f[2], cnt) && parseFloat (f[3], r.relLevelDb)
                && parseFloat (f[4], r.plr) && parseFloat (f[5], r.lra) && parseFloats (f[6], r.norm))
            {
                r.role = (int) roleId; r.count = (int) cnt;
                p.roleStats.push_back (r);
            }
        }
        else if (f[0] == "note" && f.size() >= 2)
            p.note = unescapeNote (f[1]);
        else if (f[0] == "inst" && f.size() >= 7)
        {
            InstrumentRef r;
            float roleId = 0;
            if (parseFloat (f[1], roleId) && parseFloat (f[4], r.plr) && parseFloat (f[5], r.lra) && parseFloats (f[6], r.norm))
            {
                r.role = (int) roleId; r.name = f[2]; r.path = f[3];
                p.instruments.push_back (r);
            }
        }
        else if (f[0] == "song")
        {
            SongEntry s;
            if (parseSongFields (f, s, nullptr))
                p.songs.push_back (std::move (s));
        }
        else if (f[0] == "pairbefore" || f[0] == "pairafter")
        {
            SongEntry s;
            std::string pn;
            if (! parseSongFields (f, s, &pn))
                continue;
            PairEntry* target = nullptr;
            for (auto& q : p.pairs)
                if (q.name == pn && (f[0] == "pairbefore" ? ! q.before.snap.valid : ! q.after.snap.valid))
                    target = &q;
            if (target == nullptr)
            {
                p.pairs.push_back (PairEntry{});
                target = &p.pairs.back();
                target->name = pn;
            }
            (f[0] == "pairbefore" ? target->before : target->after) = std::move (s);
        }
    }
    if (p.name.empty())
        p.name = "Profil";
    p.recompute();
    out = std::move (p);
    return true;
}

Profile Profile::merge (const Profile& a, const Profile& b, const std::string& newName)
{
    Profile m;
    m.name = newName;
    m.author = a.author;
    m.description = a.description.empty() ? b.description : a.description;
    m.note = a.note.empty() ? b.note : (b.note.empty() ? a.note : a.note + "\n\n" + b.note);
    m.pairs = a.pairs;
    m.pairs.insert (m.pairs.end(), b.pairs.begin(), b.pairs.end());
    m.instruments = a.instruments;
    m.instruments.insert (m.instruments.end(), b.instruments.begin(), b.instruments.end());
    for (auto src : { &a, &b })
        for (auto s : src->songs)
        {
            if (s.from.empty())
                s.from = src->author;
            // doppelte Songs (gleicher Name und fast gleiche Messwerte) nur einmal übernehmen
            bool dup = false;
            for (auto& e : m.songs)
                if (e.name == s.name && std::fabs (e.snap.lufs - s.snap.lufs) < 0.05f && std::fabs (e.snap.durationSec - s.snap.durationSec) < 0.5)
                    dup = true;
            if (! dup)
                m.songs.push_back (s);
        }
    const float wa = (float) std::max<size_t> (1, a.songs.size()), wb = (float) std::max<size_t> (1, b.songs.size());
    for (size_t i = 0; i < m.userTolBoost.size(); ++i)
        m.userTolBoost[i] = (a.userTolBoost[i] * wa + b.userTolBoost[i] * wb) / (wa + wb);
    for (auto src : { &a, &b })
        for (auto& r : src->roleStats)
            m.addRoleSample (r);
    m.recompute();
    return m;
}

Target Target::fromProfile (const Profile& p)
{
    Target t;
    if (p.songs.empty())
        return t;
    t.valid = true;
    t.label = p.name;
    t.numSongs = (int) p.songs.size();
    t.bandMean = p.bandMean;
    t.widthBand = p.widthBandMean;
    for (int b = 0; b < kNumBands; ++b)
    {
        const auto i = (size_t) b;
        t.tol[i] = std::max (baseTolerance (b), p.bandStd[i]) + p.userTolBoost[i];
    }
    t.lufs = p.lufsMean; t.lra = p.lraMean; t.plr = p.plrMean; t.tp = p.tpMean;
    t.widthPct = p.widthMean; t.lowWidthPct = p.lowWidthMean;
    return t;
}

Target Target::fromSong (const SongEntry& s, const BandArray& boost)
{
    Target t;
    t.valid = true;
    t.label = s.name;
    t.numSongs = 1;
    t.bandMean = normalisedBands (s.snap.bandDb);
    t.widthBand = s.snap.bandWidth;
    for (int b = 0; b < kNumBands; ++b)
        t.tol[(size_t) b] = baseTolerance (b) + boost[(size_t) b];
    t.lufs = s.snap.lufs; t.lra = s.snap.lra; t.plr = s.snap.plr(); t.tp = s.snap.truePeakDb;
    t.widthPct = s.snap.widthPct; t.lowWidthPct = s.snap.lowWidthPct;
    return t;
}
} // namespace afg
