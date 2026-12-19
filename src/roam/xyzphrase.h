#ifndef ROAM_XYZPHRASE_H_
#define ROAM_XYZPHRASE_H_

// An nfsu2.xyz passphrase as typed: "nfsu2-xyz" and 8 words, read as the fork's revived_link.cpp and th0mk's vault.ts
// read it (any case, any separators, the prefix optional). No platform calls.

#include <cstddef>
#include <string>
#include <vector>

namespace roam { namespace xyz {

const char PhrasePrefix[] = "nfsu2-xyz";
const int PhraseWords = 8;
const size_t PhraseMax = 128;           // what the keyboard takes

// The words after the prefix, lower case.
inline std::vector<std::string> phraseWords(const std::string& text)
{
    std::vector<std::string> words;
    std::string word;
    for (size_t i = 0; i <= text.size(); ++i)
    {
        char c = i < text.size() ? text[i] : 0;
        if (c >= 'A' && c <= 'Z')
            c = char(c - 'A' + 'a');
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9'))
            word += c;
        else if (!word.empty())
        {
            words.push_back(word);
            word.clear();
        }
    }
    if (words.size() >= 2 && words[0] == "nfsu2" && words[1] == "xyz")
        words.erase(words.begin(), words.begin() + 2);
    return words;
}

// "nfsu2-xyz-" and the 8 words joined by "-"; empty: no passphrase.
inline std::string phrase(const std::string& text)
{
    const std::vector<std::string> words = phraseWords(text);
    if (words.size() != size_t(PhraseWords))
        return std::string();
    std::string out = PhrasePrefix;
    for (const std::string& w : words)
        out += "-" + w;
    return out;
}

// The passphrase as shown: * a letter or digit, separators kept.
inline std::string masked(const std::string& text)
{
    std::string out;
    for (char c : text)
        out += ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) ? '*' : c;
    return out;
}

}}

#endif
