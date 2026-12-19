// The online set's parser and check; the text is src/ug2/online_set.txt, made a C string by the build.

#include "online_set.h"
#include <cctype>
#include <cstdio>
#include <cstdlib>

namespace ug2 { namespace online {

namespace
{

const char CompiledText[] =
#include "online_set_text.h"
    ;

std::string trim(const std::string& s)
{
    size_t a = 0, b = s.size();
    while (a < b && isspace(static_cast<unsigned char>(s[a])))
        ++a;
    while (b > a && isspace(static_cast<unsigned char>(s[b - 1])))
        --b;
    return s.substr(a, b - a);
}

std::vector<std::string> lines(const std::string& text)
{
    std::vector<std::string> out;
    size_t pos = 0;
    while (pos <= text.size())
    {
        size_t end = text.find('\n', pos);
        if (end == std::string::npos)
            end = text.size();
        out.push_back(trim(text.substr(pos, end - pos)));
        pos = end + 1;
    }
    return out;
}

std::string letters(const std::string& s)
{
    std::string out;
    for (char c : s)
        if (isalnum(static_cast<unsigned char>(c)))
            out += char(tolower(static_cast<unsigned char>(c)));
    return out;
}

bool number(const std::string& s, double* out)
{
    if (s.empty())
        return false;
    char* end = nullptr;
    *out = strtod(s.c_str(), &end);
    return end && *end == 0;
}

bool positive(const std::string& s, int* out)
{
    if (s.empty() || s.size() > 6 || s[0] == '0')
        return false;
    for (char c : s)
        if (c < '0' || c > '9')
            return false;
    *out = atoi(s.c_str());
    return true;
}

// "set N" or "min X.Y.Z": the word and its value.
bool keyLine(const std::string& line, std::string* word, std::string* value)
{
    const size_t space = line.find_first_of(" \t");
    if (space == std::string::npos || line.find('|') != std::string::npos)
        return false;
    *word = line.substr(0, space);
    *value = trim(line.substr(space + 1));
    return true;
}

bool parseRule(const std::string& line, Rule* rule, std::string* error)
{
    const size_t a = line.find('|'), b = a == std::string::npos ? a : line.find('|', a + 1);
    if (b == std::string::npos || line.find('|', b + 1) != std::string::npos)
        return (*error = "not <mod> | <setting> | <rule>"), false;
    const std::string mod = trim(line.substr(0, a)), setting = trim(line.substr(a + 1, b - a - 1)),
                      need = trim(line.substr(b + 1));
    const size_t space = mod.find_last_of(' ');
    if (space == std::string::npos || !isdigit(static_cast<unsigned char>(mod[space + 1])))
        return (*error = "the mod has no version"), false;
    rule->mod = trim(mod.substr(0, space));
    rule->version = mod.substr(space + 1);
    const size_t open = setting.rfind(" ("), slash = setting.find('/', open == std::string::npos ? 0 : open);
    if (open == std::string::npos || slash == std::string::npos || setting.back() != ')')
        return (*error = "the setting is not \"Name (Section/Key)\""), false;
    rule->name = trim(setting.substr(0, open));
    rule->section = setting.substr(open + 2, slash - open - 2);
    rule->key = setting.substr(slash + 1, setting.size() - slash - 2);
    if (rule->name.empty() || rule->section.empty() || rule->key.empty())
        return (*error = "the setting is not \"Name (Section/Key)\""), false;
    if (need == "any")
        rule->need = Need::Any;
    else if (need == "on")
        rule->need = Need::On;
    else if (need == "off")
        rule->need = Need::Off;
    else if (need.size() > 1 && need[0] == '=' && number(trim(need.substr(1)), &rule->value))
        rule->need = Need::Equal;
    else
        return (*error = "the rule is not any, on, off or = N"), false;
    return true;
}

std::string shown(double value)
{
    char text[32];
    snprintf(text, sizeof text, "%g", value);
    return text;
}

}

bool parseVersion(const std::string& text, int out[3])
{
    size_t pos = 0;
    for (int i = 0; i < 3; ++i)
    {
        const size_t dash = text.find('-', pos);
        const size_t end = i < 2 ? text.find('.', pos) : dash == std::string::npos ? text.size() : dash;
        if (end == std::string::npos || end == pos || end - pos > 5)
            return false;
        const std::string part = text.substr(pos, end - pos);
        if (part.size() > 1 && part[0] == '0')
            return false;
        for (char c : part)
            if (c < '0' || c > '9')
                return false;
        out[i] = atoi(part.c_str());
        pos = end + 1;
    }
    return pos != text.size();
}

int compareVersions(const std::string& a, const std::string& b, bool* ok)
{
    int x[3], y[3];
    *ok = parseVersion(a, x) && parseVersion(b, y);
    if (!*ok)
        return 0;
    for (int i = 0; i < 3; ++i)
        if (x[i] != y[i])
            return x[i] < y[i] ? -1 : 1;
    return 0;
}

bool parseRules(const std::string& text, Rules* out, std::string* error)
{
    Rules r;
    const std::vector<std::string> all = lines(text);
    for (size_t i = 0; i < all.size(); ++i)
    {
        const std::string& line = all[i];
        const std::string at = "line " + std::to_string(i + 1) + ": ";
        if (line.empty() || line[0] == '#')
            continue;
        std::string word, value;
        if (keyLine(line, &word, &value))
        {
            int v[3];
            if (word == "set" && !r.set && positive(value, &r.set))
                continue;
            if (word == "min" && r.min.empty() && parseVersion(value, v))
            {
                r.min = value;
                continue;
            }
            *error = at + "not set N or min X.Y.Z, or given twice";
            return false;
        }
        Rule rule;
        std::string why;
        if (!parseRule(line, &rule, &why))
        {
            *error = at + why;
            return false;
        }
        rule.line = int(i + 1);
        for (const Rule& other : r.rules)
            if (letters(other.mod) == letters(rule.mod) && other.section == rule.section && other.key == rule.key)
            {
                *error = at + rule.name + " has a line already";
                return false;
            }
        r.rules.push_back(rule);
    }
    if (!r.set || r.min.empty())
    {
        *error = "no set N or min X.Y.Z line";
        return false;
    }
    *out = r;
    return true;
}

namespace
{

struct Compiled
{
    Rules rules;
    std::string error;
};

const Compiled& compiledSet()
{
    static const Compiled c = [] {
        Compiled out;
        if (!parseRules(CompiledText, &out.rules, &out.error))
            out.rules = Rules();
        return out;
    }();
    return c;
}

}

const std::string& compiledError()
{
    return compiledSet().error;
}

const Rules& compiled()
{
    return compiledSet().rules;
}

bool sameMod(const std::string& ruleMod, const char* registryMod)
{
    const std::string a = letters(ruleMod), b = letters(registryMod ? registryMod : "");
    return !a.empty() && b.size() >= a.size() && b.compare(b.size() - a.size(), a.size(), a) == 0;
}

int find(const Rules& rules, const char* mod, const char* section, const char* key)
{
    for (size_t i = 0; i < rules.rules.size(); ++i)
    {
        const Rule& r = rules.rules[i];
        if (r.section == section && r.key == key && sameMod(r.mod, mod))
            return int(i);
    }
    return -1;
}

bool parsePublished(const std::string& text, Published* out)
{
    Published p;
    for (const std::string& line : lines(text))
    {
        std::string word, value;
        if (line.empty() || line[0] == '#' || !keyLine(line, &word, &value))
            continue;
        int v[3];
        if (word == "min" && parseVersion(value, v))
            p.min = value;
        else if (word == "set")
            positive(value, &p.set);
    }
    if (p.min.empty() || !p.set)
        return false;
    *out = p;
    return true;
}

std::string publishedText(const Published& published)
{
    return "# The oldest version and the online set that online play needs, from the last update check.\nmin " +
           published.min + "\nset " + std::to_string(published.set) + "\n";
}

Published choose(const std::string& savedText, const std::string& shippedText)
{
    Published p;
    if (parsePublished(savedText, &p) || parsePublished(shippedText, &p))
        return p;
    p.min = compiled().min;
    p.set = compiled().set;
    return p;
}

std::vector<std::string> packUnmet(const Rules& rules, const PackStack& stack,
                                   const std::vector<std::pair<std::string, int>>& sets)
{
    std::vector<std::string> out;
    bool any = false;
    for (const Rule& r : rules.rules)
    {
        if (r.need != Need::On || r.section != "Cars")
            continue;
        any = true;
        std::string car = r.key;
        for (char& c : car)
            c = char(toupper(static_cast<unsigned char>(c)));
        bool have = false;
        for (const std::string& c : stack.cars)
            have = have || c == car;
        if (!stack.live || !have)
            out.push_back(r.name + " must be on");
    }
    if (!any)
        return out;
    if (stack.outdated)
        out.push_back(PackVersionLine);
    else if (stack.live && out.empty() && stack.packs != sets)
    {
        bool revisions = stack.packs.size() == sets.size();
        for (size_t i = 0; revisions && i < sets.size(); ++i)
            for (const auto& p : stack.packs)
                if (p.first == sets[i].first && p.second != sets[i].second)
                    revisions = false;
        out.push_back(revisions ? PackOrderLine : PackVersionLine);
    }
    return out;
}

std::vector<std::string> unmet(const Rules& rules, const Published& published, const char* version,
                               const std::vector<Value>& values)
{
    std::vector<std::string> out;
    if (!rules.set)
    {
        out.push_back("This build's online set cannot be read: " + compiledError());
        return out;
    }
    bool ok = false;
    if (!published.min.empty() && compareVersions(version ? version : "", published.min, &ok) < 0 && ok)
        out.push_back("Update required (oldest online version " + published.min + ")");
    else if (published.set > rules.set)
        out.push_back("Update required (online set " + std::to_string(published.set) + ")");
    for (size_t i = 0; i < rules.rules.size() && i < values.size(); ++i)
    {
        const Rule& r = rules.rules[i];
        const Value& v = values[i];
        if (!v.known)
            continue;
        const bool on = v.present && v.number != 0;
        switch (r.need)
        {
        case Need::Any:
            break;
        case Need::On:
            if (!on)
                out.push_back(r.name + " must be on");
            if (!v.filesMet)
                out.push_back(r.name + " files not downloaded");
            break;
        case Need::Off:
            if (on)
                out.push_back(r.name + " must be off");
            break;
        case Need::Equal:
            if ((v.present ? v.number : v.absent) != r.value)
                out.push_back(r.name + " must be " + shown(r.value));
            break;
        }
    }
    return out;
}

}}
