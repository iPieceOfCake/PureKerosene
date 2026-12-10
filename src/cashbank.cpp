// Kerosene - Player > Cash & Bank, laid out like Menyoo's page: live balances, add / remove by account, deposits.
// All the changing goes through wallet.cpp (the game's own inventory code, build 1.0.2.1). Accounts, named as the game names them:
//   Pocket Cash        the wallet bucket (the game caps it at $20,000)
//   BuckMe Checking    the game's bank balance (every stack of the bank bucket): the number on the HUD and in the BuckMe app
//   Family Savings     the BuckMe app's savings goal: its own container, PATHSET_PLAYER_CURRENCY_BANK_SAVINGS; shown only
//   Safe / Stash Bag   the stash bucket
#include "kerosene.h"
#include <algorithm>
#include <cctype>

namespace cashbank {
namespace {

enum Account { Pocket = 0, Checking = 1, Stash = 2, AccountCount };
const char* kAccountName[AccountCount] = {"Pocket Cash", "BuckMe Checking", "Safe / Stash Bag"};
const wallet::Bucket kBucket[AccountCount] = {wallet::Bucket::Wallet, wallet::Bucket::Bank, wallet::Bucket::Stash};
int g_account = Pocket;

std::string money(int64_t v) {
    std::string d = std::to_string(v < 0 ? -v : v), out;
    for (size_t i = 0; i < d.size(); ++i) {
        if (i && (d.size() - i) % 3 == 0) out += ',';
        out += d[i];
    }
    return (v < 0 ? "-$" : "$") + out;
}

struct Balances { bool ok = false; int64_t pocket = 0, checking = 0, stash = 0, total = 0, family = -1; };
Balances g_bal;
double g_nextRead = 0;
uint32_t g_familyHash = 0x54A4FBDBu;  // PATHSET_PLAYER_CURRENCY_BANK_SAVINGS: the BuckMe app's Family Savings (found in game, stacks 5000 + 95000 = 100,000)

uint32_t joaat(const std::string& s) {
    uint32_t h = 0;
    for (char c : s) { h += uint32_t((c >= 'A' && c <= 'Z') ? c + 32 : c); h += h << 10; h ^= h >> 6; }
    h += h << 3; h ^= h >> 11; h += h << 15;
    return h;
}

int64_t sumOf(const std::vector<int64_t>& v) {
    int64_t t = 0;
    for (int64_t q : v) if (q > 0) t += q;
    return t;
}

const Balances& balances(bool force = false) {
    const double t = util::now();
    if (!force && t < g_nextRead) return g_bal;
    g_nextRead = t + 0.5;
    int64_t all[4] = {};
    Balances b;
    if (wallet::balances(all) == wallet::Result::Ok) {
        b.ok = true;
        b.pocket = all[0]; b.checking = all[1]; b.stash = all[2]; b.total = all[3];
        std::vector<int64_t> st;
        if (g_familyHash && wallet::probe(g_familyHash, &st) == wallet::Result::Ok) b.family = sumOf(st);
    }
    g_bal = b;
    return g_bal;
}

int64_t cap(Account a) { return a == Pocket ? wallet::kWalletCap : a == Checking ? wallet::kBuckMeCap : wallet::kBuckMeCap; }

int64_t current(Account a) {
    const Balances& b = balances(true);
    return a == Pocket ? b.pocket : a == Checking ? b.checking : b.stash;
}

void report(Account a, wallet::Result r, int64_t before, int64_t after, const char* what) {
    if (r == wallet::Result::Ok) {
        util::notify("%s: %s %s -> %s", kAccountName[a], what, money(before).c_str(), money(after).c_str());
    } else if (r == wallet::Result::AtLimit) {
        util::notify("%s is already full (%s)", kAccountName[a], money(cap(a)).c_str());
    } else {
        util::notify("%s not changed: %s", kAccountName[a], wallet::text(r));
    }
    balances(true);
}

// Gains in BuckMe and pocket cash go through the game's own payments, so they show the way the game's own money does:
// BuckMe with a notice and an "Unknown" entry in the app, pocket cash with the cash sound and the counter. Both update
// the HUD at once. False: not available, so the caller edits the balance directly.
// The most one add pays in: pocket cash $20,000; BuckMe the save's own limit, read live ($100,000 early on, $1,000,000
// at most). The game pays anything above that limit as $1. If the limit can't be read, $100,000 is the safe guess.
int64_t addLimit(Account a) {
    if (a == Pocket) return wallet::kWalletCap;
    const int64_t live = wallet::bankLimit();
    return std::min(live > 0 ? live : int64_t(100000), wallet::kBuckMeCap);
}

bool payInto(Account a, int64_t amount) {
    if (a == Stash || !cashpay::supported()) return false;
    const int64_t pay = std::min(amount, addLimit(a));
    if (pay <= 0) return true;
    if (!(a == Checking ? cashpay::buckMe(pay) : cashpay::pocket(pay))) return false;
    util::notify("%s: %s paid in", kAccountName[a], money(pay).c_str());
    if (pay < amount) util::notify("%s takes at most %s at a time", kAccountName[a], money(addLimit(a)).c_str());
    return true;
}

void addTo(Account a, int64_t amount) {
    if (payInto(a, amount)) return;
    int64_t before = 0, after = 0;
    const wallet::Result r = wallet::add(amount, &before, &after, kBucket[a]);
    report(a, r, before, after, "added");
    if (r == wallet::Result::Ok && after < before + amount) util::notify("%s holds at most %s here", kAccountName[a], money(cap(a)).c_str());
}

// Lowering BuckMe or pocket cash goes through the game's own removal from each cash stack (the red "- $X" with the account's
// icon, as Menyoo shows it). False: not available, so the caller edits the balance directly.
bool takeOut(Account a, int64_t target) {
    if (a == Stash || !cashpay::supported()) return false;
    std::vector<wallet::Take> plan;
    int64_t before = 0;
    if (wallet::planSet(target, &plan, &before, kBucket[a]) != wallet::Result::Ok || plan.empty()) return false;
    int64_t taken = 0;
    for (const auto& t : plan) {
        if (!cashpay::removeStack(t.item, t.qty)) break;
        taken += t.qty;
    }
    if (taken == 0) return false;
    util::notify("%s: %s taken out", kAccountName[a], money(taken).c_str());
    return true;
}

void removeFrom(Account a, int64_t amount) {
    const int64_t now = current(a);
    if (now <= 0) return util::notify("%s is empty", kAccountName[a]);
    const int64_t target = std::max<int64_t>(0, now - amount);  // 0 is allowed: the game may then delete the emptied item
    if (takeOut(a, target)) return;
    int64_t before = 0, after = 0;
    report(a, wallet::set(target, &before, &after, kBucket[a]), before, after, "removed");
}

void setTo(Account a, int64_t value) {
    if (a != Stash) {
        const int64_t target = std::max<int64_t>(0, std::min(value, cap(a))), now = current(a);
        if (target > now && payInto(a, target - now)) return;  // raising it: pay the difference
        if (target < now && takeOut(a, target)) return;        // lowering it: the game's own removal
    }
    int64_t before = 0, after = 0;
    report(a, wallet::set(std::max<int64_t>(0, std::min(value, cap(a))), &before, &after, kBucket[a]), before, after, "set");
}

bool parseMoney(const std::string& s, int64_t* out) {
    int64_t v = 0;
    bool any = false;
    for (char c : s) {
        if (std::isdigit((unsigned char)c)) { any = true; v = v * 10 + (c - '0'); if (v > 100000000000LL) return false; }
        else if (c == '$' || c == ',' || c == ' ' || c == '.') { if (c == '.') break; }
        else return false;
    }
    *out = v;
    return any;
}

void askAmount(const char* prompt, std::function<void(int64_t)> done) {
    ui::textInput(prompt, "", [done](const std::string& s) {
        int64_t v = 0;
        if (!parseMoney(s, &v) || v < 0) return util::notify("Type a whole dollar amount, like 25000");
        done(v);
    });
}

void repairCaps() {
    const Balances& b = balances(true);
    if (!b.ok) return util::notify("Can't read the balances: %s", "the game's wallet code isn't available");
    bool did = false;
    if (b.pocket > wallet::kWalletCap) {
        int64_t before = 0, after = 0;
        const wallet::Result r = wallet::set(wallet::kWalletCap, &before, &after, wallet::Bucket::Wallet);
        util::notify("Pocket Cash %s -> %s (%s)", money(before).c_str(), money(after).c_str(), wallet::text(r));
        did = true;
    }
    if (b.checking > wallet::kBuckMeCap) {
        int64_t before = 0, after = 0;
        const wallet::Result r = wallet::set(wallet::kBuckMeCap, &before, &after, wallet::Bucket::Bank);
        util::notify("BuckMe Checking %s -> %s (%s)", money(before).c_str(), money(after).c_str(), wallet::text(r));
        did = true;
    }
    if (!did) util::notify("Nothing overflowed: pocket cash %s of %s", money(b.pocket).c_str(), money(wallet::kWalletCap).c_str());
    balances(true);
}

const int64_t kAdd[] = {1000, 10000};  // larger amounts: Set Exact Cash... / Remove Custom Cash...

void section(ui::Menu& m, const char* title) {
    m.info(std::string("--  ") + title + "  --", "", [] { return std::string(); });
}

void build(ui::Menu& m) {
    std::string why;
    const bool ok = wallet::supported(&why);
    const std::string note = ok ? " Game build 1.0.2.1 only. Changes to BuckMe and pocket cash go through the game itself (adding: a payment "
                                  "from Unknown or the cash sound; removing: the red minus), shown on the HUD at once."
                                : " Not available: " + why + ".";
    wallet::probeLimits();  // once a session, read-only: where the game keeps the account limits
    section(m, "STORY MODE BALANCES");
    m.info("Pocket Cash", "Cash in your wallet. The game holds at most $20,000 here.", [] { const auto& b = balances(); return b.ok ? money(b.pocket) : std::string("n/a"); });
    m.info("BuckMe Checking", "Your BuckMe checking account: the number on the HUD and at the top of the BuckMe app.", [] { const auto& b = balances(); return b.ok ? money(b.checking) : std::string("n/a"); });
    m.info("Total Net Cash", "The game's own total (pocket cash, BuckMe checking and the stash).", [] { const auto& b = balances(); return b.ok ? money(b.total) : std::string("n/a"); }).bold();
    m.info("Family Savings", "The savings goal in the BuckMe app. Shown only: it can't be added to or removed here.", [] {
        const auto& b = balances();
        return !b.ok ? std::string("n/a") : b.family >= 0 ? money(b.family) : std::string("n/a");
    });
    m.action("Refresh Live Balances", "Reads the balances again now.", [] { balances(true); util::notify("Balances refreshed"); });
    m.action("Repair Overflowed Cash Caps", "If an account holds more than the game allows (pocket cash over $20,000 makes shops reject your purchases), "
             "brings it back down to the limit.", [] { repairCaps(); });
    if (ok) m.exp(); else m.na();  // the one EXP row on this page

    section(m, "ADD WEALTH");
    if (g_account != Pocket && g_account != Checking) g_account = Pocket;
    m.list("Cash Account", &g_account, {kAccountName[0], kAccountName[1]},
           "Which account the add and remove rows below change.", [] { ui::refresh(); });
    const Account a = Account(g_account);
    for (int64_t v : kAdd) {
        m.action("Add " + money(v) + " (" + kAccountName[a] + ")", "Adds " + money(v) + " to " + kAccountName[a] + "." + note,
                 [v] { addTo(Account(g_account), v); });
        if (!ok) m.na();
    }
    m.action("Add Custom Cash... (" + std::string(kAccountName[a]) + ")",
             "Type an amount to add. Pocket cash takes at most $20,000 at a time, BuckMe at most its account limit "
             "($1,000,000 at the most); a larger amount is brought down to it." + note,
             [] { askAmount("Add (whole dollars):", [](int64_t v) { addTo(Account(g_account), v); }); });
    if (!ok) m.na();

    section(m, "REMOVE WEALTH");
    for (int64_t v : kAdd) {
        m.action("Remove " + money(v) + " (" + kAccountName[a] + ")", "Takes " + money(v) + " out of " + kAccountName[a] + ". Down to $0 is allowed; the game may then remove the empty cash item, and Add needs one to exist (pick up any cash to get it back)." + note,
                 [v] { removeFrom(Account(g_account), v); });
        if (!ok) m.na();
    }
    m.action("Remove Custom Cash... (" + std::string(kAccountName[a]) + ")", "Type an amount to take out." + note,
             [] { askAmount("Remove (whole dollars):", [](int64_t v) { removeFrom(Account(g_account), v); }); });
    if (!ok) m.na();
    m.action("Zero Out Account (" + std::string(kAccountName[a]) + ")", "Takes the account to exactly $0. The game may then remove the empty cash item, and Add needs one to exist (pick up any cash to get it back)." + note,
             [] { setTo(Account(g_account), 0); });
    if (!ok) m.na();
}

}  // namespace

void fill(int menuId) {
    ui::get(menuId).rebuild = [](ui::Menu& m) {
        m.items.clear();
        build(m);
    };
}

}  // namespace cashbank
