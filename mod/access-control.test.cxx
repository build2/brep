// file      : mod/access-control.test.cxx -*- C++ -*-
// license   : MIT; see accompanying LICENSE file

#include <mod/access-control.hxx>

#include <sstream>
#include <iostream>
#include <exception>

#include <libbutl/json/parser.hxx>

#undef NDEBUG
#include <cassert>

using namespace std;
using namespace butl;

namespace brep
{
  static string
  str (const json::invalid_json_input& e)
  {
    ostringstream os;
    os << e.name << ':' << e.line << ':' << e.column << ": error: "
       << e.what ();
    return os.str ();
  }

  static bool
  parsing_error (const string& s, const string& err)
  {
    istringstream is (s);

    try
    {
      access_control::parse_rules (is, "t");
      cerr << "parsed successfully" << endl;
      return false;
    }
    catch (const json::invalid_json_input& e)
    {
      string es (str (e));
      bool r (es == err);

      if (!r)
        cerr << "actual: " << es << endl;

      return r;
    }
  }

  static bool
  parsing_error (const string& s,
                 const strings& valid_properties,
                 const string& err)
  {
    istringstream is (s);

    try
    {
      access_control::parse_rules (is, "t", valid_properties);
      cerr << "parsed successfully" << endl;
      return false;
    }
    catch (const json::invalid_json_input& e)
    {
      string es (str (e));
      bool r (es == err);

      if (!r)
        cerr << "actual: " << es << endl;

      return r;
    }
  }

  static int
  main (int, char*[])
  {
    using namespace access_control;

    {
      istringstream is ("");
      vector<rule> rs (parse_rules (is, "test0"));

      assert (rs.empty ());

      assert (authorize (vector<property> (), rs) == nullopt);
    }

    {
      // Parse.
      //
      istringstream is (R"delim(
        deny-repository: {match-regex: 'https://example\.com/bad.*', deny-reason: 'policy violation'}
        allow-repository: {match-regex: 'https://example\.com/good.*'}
        repository: {
          match-regex: 'https://example\.com/bot.*'
          deny-reason: 'AI bot'
          deny-user-agent: {match-wildcard: '*scraper*', deny-reason: 'scraper bot'}
          deny-user-agent: {match-wildcard: '*'}
        }
        )delim");

      vector<rule> rs (
        parse_rules (is, "test1", strings ({"repository", "user-agent"})));

      assert (rs.size () == 4);

      {
        const rule& r (rs[0]);

        assert (r.status == status::deny                                &&
                r.conditions.size () == 1                               &&
                r.conditions[0].property_name == "repository"           &&
                r.conditions[0].predicate.type == predicate_type::regex &&
                r.reason == "policy violation");
      }
      {
        const rule& r (rs[1]);

        assert (r.status == status::allow                               &&
                r.conditions.size () == 1                               &&
                r.conditions[0].property_name == "repository"           &&
                r.conditions[0].predicate.type == predicate_type::regex &&
                !r.reason);
      }
      {
        const rule& r (rs[2]);

        assert (r.status == status::deny                                   &&
                r.conditions.size () == 2                                  &&
                r.conditions[0].property_name == "repository"              &&
                r.conditions[0].predicate.type == predicate_type::regex    &&
                r.conditions[1].property_name == "user-agent"              &&
                r.conditions[1].predicate.type == predicate_type::wildcard &&
                r.conditions[1].predicate.wildcard == "*scraper*"          &&
                r.reason == "scraper bot");
      }
      {
        const rule& r (rs[3]);

        assert (r.status == status::deny                                   &&
                r.conditions.size () == 2                                  &&
                r.conditions[0].property_name == "repository"              &&
                r.conditions[0].predicate.type == predicate_type::regex    &&
                r.conditions[1].property_name == "user-agent"              &&
                r.conditions[1].predicate.type == predicate_type::wildcard &&
                r.conditions[1].predicate.wildcard == "*"                  &&
                r.reason == "AI bot");
      }

      // Authorize.
      //
      {
        vector<property> ps ({
            property {"repository", "https://example.com/repo.git"}});

        assert (!authorize (ps, rs));
      }
      {
        vector<property> ps ({
            property {"repository", "https://example.com/bad.git"}});

        optional<authorize_result> a (authorize (ps, rs));
        assert (a && a->status == status::deny && a->reason == "policy violation");
      }
      {
        vector<property> ps ({
            property {"repository", "https://example.com/good.git"}});

        optional<authorize_result> a (authorize (ps, rs));
        assert (a && a->status == status::allow && !a->reason);
      }
      {
        vector<property> ps ({
            property {"repository", "https://example.com/bot.git"},
            property {"user-agent", "sky scraper"}});

        optional<authorize_result> a (authorize (ps, rs));
        assert (a && a->status == status::deny && a->reason == "scraper bot");
      }
      {
        vector<property> ps ({
            property {"repository", "https://example.com/bot.git"},
            property {"user-agent", "some bot"}});

        optional<authorize_result> a (authorize (ps, rs));
        assert (a && a->status == status::deny && a->reason == "AI bot");
      }
      {
        vector<property> ps ({
            property {"repository", "https://example.com/repo.git"},
            property {"repository", "https://example.com/bot.git"},
            property {"user-agent", "some bot"}});

        optional<authorize_result> a (authorize (ps, rs));
        assert (a && a->status == status::deny && a->reason == "AI bot");
      }
      try
      {
        vector<property> ps ({
            property {"repository", "https://example.com/bot.git"}});

        optional<authorize_result> a (authorize (ps, rs));
        assert (a && a->status == status::allow && !a->reason);
      }
      catch (const invalid_argument& e) {} // user-agent is required for authorization.
    }

    // Invalid authorization config.
    //
    assert (
      parsing_error (
        "deny-reason: {match-regex: 'https://example\\.com/bad.*', deny-reason: 'policy violation'}",
        "t:1:1: error: invalid property name 'reason'"));

    assert (
      parsing_error (
        "deny-repository: {match-regex: 'https://example\\.com/bad.*', some-reason: 'policy violation'}",
        "t:1:62: error: invalid attribute 'some-reason' for repository rule"));

    assert (
      parsing_error (
        "deny-repository: {deny-reason: 'policy violation'}",
        "t:1:50: error: no predicate for repository rule"));

    assert (
      parsing_error (
        "deny-repository: {deny-reason: ''}",
        "t:1:32: error: empty deny reason for repository rule"));

    assert (
      parsing_error (
        "deny-repository: {match-some: 'a'}",
        "t:1:19: error: invalid predicate 'match-some' for repository rule"));

    assert (
      parsing_error (
        "deny-repository: {match-regex: ''}",
        "t:1:32: error: empty regex for repository rule"));

    assert (
      parsing_error (
        "deny-repository: {match-wildcard: ''}",
        "t:1:35: error: empty wildcard for repository rule"));

    assert (
      parsing_error (
        "deny-repository: {match-regex: '*'}",
        "t:1:32: error: invalid regex '*' for repository rule: '*', '?', '+' or '{' does not follow sub-expression"));

    assert (
      parsing_error (
        "deny-repository: {match-wildcard: '*', match-regex: '.*'}",
        "t:1:40: error: multiple predicates for repository rule"));

    assert (
      parsing_error (
        "deny-repository: {match-wildcard: '*'}", strings ({"user-agent"}),
        "t:1:1: error: unknown property name 'repository'"));

    assert (
      parsing_error (
        "repository: {match-wildcard: '*'}",
        "t:1:33: error: no rules in repository rule group"));

    assert (
      parsing_error (
        "repository: {match-some: '*'}",
        "t:1:14: error: invalid predicate 'match-some' for repository rule group"));

    return 0;
  }
}

int
main (int argc, char* argv[])
{
  try
  {
    return brep::main (argc, argv);
  }
  catch (const json::invalid_json_input& e)
  {
    cerr << brep::str (e) << endl;
    return 1;
  }
  catch (const std::exception& e)
  {
    cerr << e.what () << endl;
    return 1;
  }
}
