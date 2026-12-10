#include "github/contrib_languages.h"

#include <algorithm>

namespace bh {
namespace {

// 저장소별로 센 contribution 종류. 응답도 이 순서로 읽음 (triggers.py _LANG_KINDS 와 같은 순서라야
// 점수가 같은 언어끼리의 순서도 같아짐)
constexpr const char* kKinds[] = {"commitContributionsByRepository", "issueContributionsByRepository",
                                  "pullRequestContributionsByRepository",
                                  "pullRequestReviewContributionsByRepository"};

}  // namespace

const char* const kContribLanguagesQuery =
    "query($from: DateTime!, $to: DateTime!) { viewer { contributionsCollection(from: $from, to: $to) { "
    "commitContributionsByRepository { repository { primaryLanguage { name } } contributions { totalCount } } "
    "issueContributionsByRepository { repository { primaryLanguage { name } } contributions { totalCount } } "
    "pullRequestContributionsByRepository { repository { primaryLanguage { name } } contributions { totalCount } } "
    "pullRequestReviewContributionsByRepository { repository { primaryLanguage { name } } contributions { totalCount } } "
    "} } }";

std::vector<std::pair<std::string, double>> ContributionLanguageScores(const json::Value& collection) {
    std::vector<std::pair<std::string, double>> score;
    for (const char* kind : kKinds) {
        const json::Value* list = collection.Get(kind);
        if (!list || list->type != json::Value::Type::Array) continue;
        for (const auto& item : list->arr) {
            const json::Value* repo = item.Get("repository");
            const json::Value* lang = repo ? repo->Get("primaryLanguage") : nullptr;
            const std::string name = lang ? lang->Str("name") : std::string();
            const json::Value* c = item.Get("contributions");
            const double n = c ? c->Num("totalCount", 0) : 0;   // 커밋은 커밋 수
            if (name.empty() || n <= 0) continue;
            auto it = std::find_if(score.begin(), score.end(), [&](const auto& kv) { return kv.first == name; });
            if (it == score.end()) score.emplace_back(name, n);
            else it->second += n;
        }
    }
    return score;
}

}  // namespace bh
