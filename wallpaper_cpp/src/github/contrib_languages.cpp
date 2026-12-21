#include "github/contrib_languages.h"

#include <algorithm>

namespace bh {
namespace {

// 저장소별로 센 contribution 종류. 응답도 이 순서로 읽음 (점수가 같은 언어끼리는 처음 나온 순서를 따름)
constexpr const char* kKinds[] = {"commitContributionsByRepository", "issueContributionsByRepository",
                                  "pullRequestContributionsByRepository",
                                  "pullRequestReviewContributionsByRepository"};

}  // namespace

const char* const kContribLanguagesFields =
    "commitContributionsByRepository { repository { nameWithOwner primaryLanguage { name } } contributions { totalCount } } "
    "issueContributionsByRepository { repository { nameWithOwner primaryLanguage { name } } contributions { totalCount } } "
    "pullRequestContributionsByRepository { repository { nameWithOwner primaryLanguage { name } } contributions { totalCount } } "
    "pullRequestReviewContributionsByRepository { repository { nameWithOwner primaryLanguage { name } } contributions { totalCount } }";

std::string ContributionsQuery(const std::string& fields, bool byLogin) {
    return std::string("query($from: DateTime!, $to: DateTime!") + (byLogin ? ", $login: String!" : "") + ") { " +
           (byLogin ? "user(login: $login)" : "viewer") + " { contributionsCollection(from: $from, to: $to) { " +
           fields + " } } }";
}

const std::string kContribLanguagesQuery = ContributionsQuery(kContribLanguagesFields, false);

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

std::vector<RepoActivity> ContributionRepoScores(const json::Value& collection) {
    std::vector<RepoActivity> out;
    for (const char* kind : kKinds) {
        const json::Value* list = collection.Get(kind);
        if (!list || list->type != json::Value::Type::Array) continue;
        for (const auto& item : list->arr) {
            const json::Value* repo = item.Get("repository");
            const std::string name = repo ? repo->Str("nameWithOwner") : std::string();
            const json::Value* lang = repo ? repo->Get("primaryLanguage") : nullptr;
            const json::Value* c = item.Get("contributions");
            const int n = c ? static_cast<int>(c->Num("totalCount", 0)) : 0;
            if (name.empty() || n <= 0) continue;
            auto it = std::find_if(out.begin(), out.end(), [&](const RepoActivity& r) { return r.name == name; });
            if (it == out.end()) out.push_back({name, lang ? lang->Str("name") : std::string(), n});
            else it->n += n;
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const RepoActivity& a, const RepoActivity& b) { return a.n > b.n; });
    if (out.size() > kMaxRepos) out.resize(kMaxRepos);
    return out;
}

}  // namespace bh
