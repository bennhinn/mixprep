#include "NamingRules.h"
#include "BinaryData.h"

namespace mixprep
{
using juce::String;

String NamingRules::builtInJson()
{
    return String::fromUTF8 (MixPrepData::default_json, MixPrepData::default_jsonSize);
}

NamingRules NamingRules::builtIn()
{
    String error;
    auto rules = fromJson (builtInJson(), error);
    jassert (rules.has_value());
    return *rules;
}

std::optional<NamingRules> NamingRules::fromJson (const String& text, String& error)
{
    juce::var root;
    if (auto result = juce::JSON::parse (text, root); result.failed())
    {
        error = result.getErrorMessage();
        return {};
    }

    NamingRules rules;

    auto* groupList = root["groups"].getArray();
    auto* instrumentList = root["instruments"].getArray();
    if (groupList == nullptr || instrumentList == nullptr)
    {
        error = "rules need a \"groups\" list and an \"instruments\" list";
        return {};
    }

    for (auto& g : *groupList)
        rules.groups.add (g.toString());

    for (auto& entry : *instrumentList)
    {
        Instrument inst;
        inst.label = entry["label"].toString().trim();
        inst.group = entry["group"].toString();
        inst.generic = entry["generic"];
        inst.order = (int) rules.instruments.size();

        auto* aliasList = entry["aliases"].getArray();
        if (inst.label.isEmpty() || aliasList == nullptr)
        {
            error = "every instrument needs a \"label\" and an \"aliases\" list (entry "
                    + String (inst.order + 1) + ")";
            return {};
        }
        if (! rules.groups.contains (inst.group))
        {
            error = "instrument \"" + inst.label + "\" uses group \"" + inst.group
                    + "\", which isn't in \"groups\"";
            return {};
        }

        const auto strength = entry.getProperty ("strength", "strong").toString();
        if (strength == "weak")          inst.strength = Strength::weak;
        else if (strength == "override") inst.strength = Strength::override_;
        else if (strength != "strong")
        {
            error = "instrument \"" + inst.label + "\" has unknown strength \"" + strength + "\"";
            return {};
        }

        for (auto& a : *aliasList)
        {
            const auto words = juce::StringArray::fromTokens (a.toString().toLowerCase(), " ", "");
            rules.longestPhrase = juce::jmax (rules.longestPhrase, words.size());
            rules.aliases[words.joinIntoString (" ")] = rules.instruments.size();
        }
        rules.instruments.push_back (inst);
    }

    if (auto* q = root["qualifiers"].getDynamicObject())
        for (auto& p : q->getProperties())
            if (auto* words = p.value.getArray())
                for (auto& w : *words)
                    rules.qualifiers[w.toString().toLowerCase()] = p.name.toString();

    if (auto* list = root["ignore"].getArray())
        for (auto& w : *list)
            rules.ignored.add (w.toString().toLowerCase());

    return rules;
}

const Instrument* NamingRules::findInstrument (const String& phrase) const
{
    const auto it = aliases.find (phrase);
    return it != aliases.end() ? &instruments[it->second] : nullptr;
}

const String* NamingRules::findQualifier (const String& word) const
{
    const auto it = qualifiers.find (word);
    return it != qualifiers.end() ? &it->second : nullptr;
}

} // namespace mixprep
