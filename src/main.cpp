#include <algorithm>
#include <cstring>
#include <fstream>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

using namespace std;

using DocId = int;
using Position = int;
using Posting = pair<DocId, Position>;
using InvertedIndex = unordered_map<string, vector<Posting>>;

string to_lower(const string &s) {
  string res;
  res.reserve(s.size());
  for (unsigned char c : s) {
    res.push_back(static_cast<char>(tolower(c)));
  }
  return res;
}

vector<string> tokenize(const string &line) {
  vector<string> tokens;
  string cur;

  auto flush = [&]() {
    if (!cur.empty()) {
      tokens.push_back(cur);
      cur.clear();
    }
  };

  for (unsigned char c : line) {
    if (isalpha(c) || c == '\'') {
      cur.push_back(static_cast<char>(c));
    } else {
      flush();
    }
  }
  flush();
  return tokens;
}

string stem(const string &token) {
  auto is_consonant = [](const string &w, size_t i, const auto &self) -> bool {
    char c = w[i];
    switch (c) {
    case 'a':
    case 'e':
    case 'i':
    case 'o':
    case 'u':
      return false;
    case 'y':
      return i == 0 ? true : !self(w, i - 1, self);
    default:
      return true;
    }
  };
  function<int(const string &, size_t)> measure = [&](const string &w,
                                                      size_t len) {
    size_t i = 0;
    int m = 0;
    while (true) {
      while (i < len && is_consonant(w, i, is_consonant))
        ++i;
      if (i == len)
        return m;
      while (i < len && !is_consonant(w, i, is_consonant))
        ++i;
      ++m;
      if (i == len)
        return m;
    }
  };
  auto has_vowel = [&](const string &w, size_t len) {
    for (size_t i = 0; i < len; ++i) {
      if (!is_consonant(w, i, is_consonant))
        return true;
    }
    return false;
  };
  auto double_consonant = [&](const string &w) {
    size_t n = w.size();
    return n >= 2 && w[n - 1] == w[n - 2] &&
           is_consonant(w, n - 1, is_consonant);
  };
  auto cvc = [&](const string &w, size_t len) {
    if (len < 3)
      return false;
    size_t i = len - 1;
    if (!is_consonant(w, i, is_consonant) || w[i] == 'w' || w[i] == 'x' ||
        w[i] == 'y')
      return false;
    if (is_consonant(w, i - 1, is_consonant))
      return false;
    if (!is_consonant(w, i - 2, is_consonant))
      return false;
    return true;
  };
  auto ends_with = [](const string &w, const string &suffix) {
    if (suffix.size() > w.size())
      return false;
    return equal(suffix.rbegin(), suffix.rend(), w.rbegin());
  };
  auto replace_suffix = [&](string &w, const string &suffix,
                            const string &replacement, int min_measure) {
    if (!ends_with(w, suffix))
      return false;
    size_t base = w.size() - suffix.size();
    if (measure(w, base) < min_measure)
      return false;
    w.replace(base, suffix.size(), replacement);
    return true;
  };

  string w = token;
  if (w.size() <= 2)
    return w;

  if (ends_with(w, "sses")) {
    w.resize(w.size() - 2);
  } else if (ends_with(w, "ies")) {
    w.replace(w.size() - 3, 3, "i");
  } else if (ends_with(w, "ss")) {
    // nothing
  } else if (ends_with(w, "s")) {
    w.pop_back();
  }

  if (ends_with(w, "eed")) {
    replace_suffix(w, "eed", "ee", 1);
  } else {
    bool did_replace = false;
    if (ends_with(w, "ed") && has_vowel(w, w.size() - 2)) {
      w.resize(w.size() - 2);
      did_replace = true;
    } else if (ends_with(w, "ing") && has_vowel(w, w.size() - 3)) {
      w.resize(w.size() - 3);
      did_replace = true;
    }
    if (did_replace) {
      if (ends_with(w, "at") || ends_with(w, "bl") || ends_with(w, "iz")) {
        w.push_back('e');
      } else if (double_consonant(w)) {
        char last = w.back();
        if (last != 'l' && last != 's' && last != 'z') {
          w.pop_back();
        }
      } else if (measure(w, w.size()) == 1 && cvc(w, w.size())) {
        w.push_back('e');
      }
    }
  }

  if (ends_with(w, "y") && has_vowel(w, w.size() - 1)) {
    w.back() = 'i';
  }

  struct Rule {
    const char *suffix;
    const char *replacement;
    int min_measure;
  };
  auto apply_rules = [&](string &word, const Rule *rules, size_t count) {
    for (size_t i = 0; i < count; ++i) {
      const Rule &r = rules[i];
      if (ends_with(word, r.suffix)) {
        size_t base = word.size() - strlen(r.suffix);
        if (measure(word, base) >= r.min_measure) {
          word.replace(base, strlen(r.suffix), r.replacement);
        }
        return true;
      }
    }
    return false;
  };

  static const Rule step2[] = {
      {"ational", "ate", 1}, {"tional", "tion", 1}, {"enci", "ence", 1},
      {"anci", "ance", 1},   {"izer", "ize", 1},    {"abli", "able", 1},
      {"alli", "al", 1},     {"entli", "ent", 1},   {"eli", "e", 1},
      {"ousli", "ous", 1},   {"ization", "ize", 1}, {"ation", "ate", 1},
      {"ator", "ate", 1},    {"alism", "al", 1},    {"iveness", "ive", 1},
      {"fulness", "ful", 1}, {"ousness", "ous", 1}, {"aliti", "al", 1},
      {"iviti", "ive", 1},   {"biliti", "ble", 1},  {"logi", "log", 1}};
  apply_rules(w, step2, sizeof(step2) / sizeof(step2[0]));

  static const Rule step3[] = {{"icate", "ic", 1}, {"ative", "", 1},
                               {"alize", "al", 1}, {"iciti", "ic", 1},
                               {"ical", "ic", 1},  {"ful", "", 1},
                               {"ness", "", 1}};
  apply_rules(w, step3, sizeof(step3) / sizeof(step3[0]));

  static const Rule step4[] = {
      {"al", "", 2},    {"ance", "", 2}, {"ence", "", 2}, {"er", "", 2},
      {"ic", "", 2},    {"able", "", 2}, {"ible", "", 2}, {"ant", "", 2},
      {"ement", "", 2}, {"ment", "", 2}, {"ent", "", 2},  {"ou", "", 2},
      {"ism", "", 2},   {"ate", "", 2},  {"iti", "", 2},  {"ous", "", 2},
      {"ive", "", 2},   {"ize", "", 2}};
  if (!apply_rules(w, step4, sizeof(step4) / sizeof(step4[0]))) {
    if (ends_with(w, "ion")) {
      size_t base = w.size() - 3;
      if (base > 0 && (w[base - 1] == 's' || w[base - 1] == 't') &&
          measure(w, base) >= 2) {
        w.resize(base);
      }
    }
  }

  if (ends_with(w, "e")) {
    size_t base = w.size() - 1;
    int m = measure(w, base);
    if (m > 1 || (m == 1 && !cvc(w, base))) {
      w.pop_back();
    }
  }

  if (measure(w, w.size()) > 1 && double_consonant(w) && w.back() == 'l') {
    w.pop_back();
  }

  return w;
}

unordered_set<string> load_stopwords(const string &path) {
  ifstream in(path);
  if (!in) {
    throw runtime_error("Cannot open stopwords file: " + path);
  }
  unordered_set<string> stop;
  string w;
  while (in >> w) {
    stop.insert(to_lower(w));
  }
  return stop;
}

void index_document(const string &text, DocId doc_id,
                    const unordered_set<string> &stopwords,
                    InvertedIndex &index) {
  vector<string> tokens = tokenize(text);

  Position pos = 0;
  for (string &tok : tokens) {
    string w = to_lower(tok);

    if (stopwords.find(w) != stopwords.end())
      continue;

    string s = stem(w);

    index[s].push_back({doc_id, pos});
    ++pos;
  }
}

InvertedIndex build_index(const string &docs_path,
                          const unordered_set<string> &stopwords) {
  ifstream in(docs_path);
  if (!in) {
    throw runtime_error("Cannot open documents file: " + docs_path);
  }

  InvertedIndex index;
  string line;
  DocId doc_id = 0;

  while (getline(in, line)) {
    index_document(line, doc_id, stopwords, index);
    ++doc_id;
  }

  return index;
}

void query_loop(const InvertedIndex &index) {
  cout << "Enter query words (Ctrl+D to end):\n";
  string q;
  while (true) {
    cout << "> ";
    if (!(cin >> q))
      break;

    string w = to_lower(q);
    w = stem(w);

    auto it = index.find(w);
    if (it == index.end()) {
      cout << "No occurrences.\n";
      continue;
    }
    for (const Posting &p : it->second) {
      cout << "(" << p.first << ", " << w << ", " << p.second << ")\n";
    }
  }
}

int main(int argc, char **argv) {
  if (argc != 3) {
    cerr << "Usage: " << argv[0] << " <documents.txt> <stopwords.txt>\n";
    return 1;
  }

  try {
    string docs_path = argv[1];
    string stopwords_path = argv[2];

    auto stopwords = load_stopwords(stopwords_path);
    auto index = build_index(docs_path, stopwords);
    query_loop(index);
  } catch (const exception &e) {
    cerr << "Error: " << e.what() << "\n";
    return 1;
  }

  return 0;
}
