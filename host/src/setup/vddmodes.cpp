// PadDisplay by Nezucloud. Copyright (c) 2026 Nezucloud.
// SPDX-License-Identifier: MIT
#include "vddmodes.h"

#include <algorithm>
#include <cstdlib>

namespace pd
{
    namespace
    {

        constexpr char kSizeOpen[] = "<resolution>", kSizeClose[] = "</resolution>";
        constexpr char kRateOpen[] = "<g_refresh_rate>";

        struct ListedSize
        {
            VddSize size;
            size_t begin = 0, end = 0; // of its element in the XML, with the white space before it
        };

        int NumberIn(const std::string &element, const std::string &tag)
        {
            const size_t at = element.find("<" + tag + ">");
            return at == std::string::npos ? 0 : std::atoi(element.c_str() + at + tag.size() + 2);
        }

        std::vector<ListedSize> ListSizes(const std::string &xml)
        {
            std::vector<ListedSize> sizes;
            for (size_t at = 0; (at = xml.find(kSizeOpen, at)) != std::string::npos;)
            {
                const size_t close = xml.find(kSizeClose, at);
                if (close == std::string::npos)
                    break;
                const std::string element = xml.substr(at, close - at);
                const size_t before = xml.find_last_not_of(" \t\r\n", at - 1);
                const size_t end = close + sizeof(kSizeClose) - 1;
                sizes.push_back({{NumberIn(element, "width"), NumberIn(element, "height")}, before == std::string::npos ? at : before + 1, end});
                at = end;
            }
            return sizes;
        }

        std::vector<int> ListRates(const std::string &xml)
        {
            std::vector<int> rates;
            for (size_t at = 0; (at = xml.find(kRateOpen, at)) != std::string::npos; at += sizeof(kRateOpen) - 1)
                rates.push_back(std::atoi(xml.c_str() + at + sizeof(kRateOpen) - 1));
            return rates;
        }

        bool Contains(const std::vector<VddSize> &sizes, VddSize size) { return std::find(sizes.begin(), sizes.end(), size) != sizes.end(); }

        // Removes sizes that match droppable, the oldest first, until the file is within the limit.
        template <class Droppable>
        void DropSizes(std::string &xml, Droppable &&droppable)
        {
            while (CountVddModes(xml) > kMaxVddModes)
            {
                const std::vector<ListedSize> sizes = ListSizes(xml);
                const auto it = std::find_if(sizes.begin(), sizes.end(), [&](const ListedSize &s)
                                             { return droppable(s.size); });
                if (it == sizes.end())
                    return;
                xml.erase(it->begin, it->end - it->begin);
            }
        }

        bool InsertBefore(std::string &xml, const char *closingTag, const std::string &text)
        {
            const size_t at = xml.find(closingTag);
            if (at == std::string::npos)
                return false;
            xml.insert(at, text);
            return true;
        }

    } // namespace

    size_t CountVddModes(const std::string &xml) { return ListSizes(xml).size() * (ListRates(xml).size() + 1); }

    VddModeEdit AddVddMode(std::string &xml, VddSize size, int hz, const std::vector<VddSize> &defaults, const std::vector<VddSize> &saved)
    {
        const std::vector<ListedSize> sizes = ListSizes(xml);
        const std::vector<int> rates = ListRates(xml);
        const bool hasSize = std::any_of(sizes.begin(), sizes.end(), [&](const ListedSize &s)
                                         { return s.size == size; });
        const bool hasRate = hz <= 0 || std::find(rates.begin(), rates.end(), hz) != rates.end();
        if (hasSize && hasRate)
            return VddModeEdit::AlreadyThere;

        std::string edited = xml;
        if (!hasSize && !InsertBefore(edited, "</resolutions>", "  <resolution>\n      <width>" + std::to_string(size.width) + "</width>\n      <height>" + std::to_string(size.height) + "</height>\n      <refresh_rate>60</refresh_rate>\n    </resolution>\n  "))
            return VddModeEdit::Failed;
        if (!hasRate && !InsertBefore(edited, "</global>", "  <g_refresh_rate>" + std::to_string(hz) + "</g_refresh_rate>\n  "))
            return VddModeEdit::Failed;

        auto needed = [&](VddSize s)
        { return s == size || Contains(saved, s); };
        DropSizes(edited, [&](VddSize s)
                  { return !needed(s) && !Contains(defaults, s); });
        DropSizes(edited, [&](VddSize s)
                  { return !needed(s); });
        if (CountVddModes(edited) > kMaxVddModes)
            return VddModeEdit::Failed;
        xml = std::move(edited);
        return VddModeEdit::Added;
    }

} // namespace pd
