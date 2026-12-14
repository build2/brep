// file      : mod/access-control.cxx -*- C++ -*-
// license   : MIT; see accompanying LICENSE file

#include <mod/access-control.hxx>

#include <libbutl/fdstream.hxx>
#include <libbutl/path-pattern.hxx>

#include <libbutl/json/parser.hxx>

using namespace std;
using namespace butl;

namespace brep
{
  namespace access_control
  {
    vector<rule>
    parse_rules (istream& is,
                 const string& name,
                 const strings& vps)
    {
      json::parser p (is, name, json::language::json5e);

      using event = json::event;

      auto bad_json = [&p] (string d)
      {
        throw json::invalid_json_input (p.input_name,
                                        p.line (),
                                        p.column (),
                                        p.position (),
                                        move (d));
      };

      auto bad_member = [&p, &bad_json] (const string& what)
      {
        bad_json ("invalid attribute '" + p.name () + "' for " + what);
      };

      auto no_predicate = [&bad_json] (const string& what)
      {
        bad_json ("no predicate for " + what);
      };

      auto verify_property_name = [&vps, &bad_json] (const string& n)
      {
        if (n.empty ()                      ||
            n == "reason"                   ||
            n.compare (0, 6, "match-") == 0 ||
            n.compare (0, 5, "deny-")  == 0 ||
            n.compare (0, 6, "allow-") == 0)
          bad_json ("invalid property name '" + n + "'");

        if (!vps.empty () && find (vps.begin (), vps.end (), n) == vps.end ())
          bad_json ("unknown property name '" + n + "'");
      };

      // Parse a predicate (match-* member).
      //
      auto parse_predicate = [&p, &bad_json] (optional<predicate>& pred,
                                              const string& what)
      {
        // enter: after name
        // leave: after string

        const string& n (p.name ());

        predicate_type t;

        if (n == "match-regex")
          t = predicate_type::regex;
        else if (n == "match-wildcard")
          t = predicate_type::wildcard;
        else
          bad_json ("invalid predicate '" + n + "' for " + what);

        if (pred)
          bad_json ("multiple predicates for " + what);

        string v (p.next_expect_string ());

        switch (t)
        {
        case predicate_type::regex:
          {
            if (v.empty ())
              bad_json ("empty regex for " + what);

            try
            {
              pred = predicate (regex::regex (v));
            }
            catch (const regex::regex_error& e)
            {
              bad_json ("invalid regex '" + v  + "' for " + what + ": " +
                        e.what ());
            }

            break;
          }
        case predicate_type::wildcard:
          {
            if (v.empty ())
              bad_json ("empty wildcard for " + what);

            pred = predicate (move (v));
            break;
          }
        }
      };

      // Parse a deny reason (deny-reason member).
      //
      auto parse_deny_reason = [&p, &bad_json] (optional<string>& reason,
                                                const string& what)
      {
        // enter: after name
        // leave: after string

        if (reason)
          bad_json ("multiple deny reasons for " + what);

        string v (p.next_expect_string ());

        if (v.empty ())
          bad_json ("empty deny reason for " + what);

        reason = move (v);
      };

      // Parse a rule.
      //
      auto parse_rule = [&p,
                         &parse_predicate,
                         &parse_deny_reason,
                         &bad_member,
                         &no_predicate]
                        (status s, string property)
      {
        // enter: after name
        // leave: after end_object

        p.next_expect (event::begin_object);

        optional<predicate> pred;
        optional<string> deny_reason;

        string what (property + " rule");
        while (p.next_expect (event::name, event::end_object))
        {
          const string& n (p.name ());

          if (n.compare (0, 6, "match-") == 0)
            parse_predicate (pred, what);
          else if (n == "deny-reason")
            parse_deny_reason (deny_reason, what);
          else
            bad_member (what);
        }

        if (!pred)
          no_predicate (what);

        return rule (
          s,
          vector<condition> ({condition {move (property), move (*pred)}}),
          move (deny_reason));
      };

      // Parse a rule group.
      //
      auto parse_group = [&p,
                          &parse_predicate,
                          &parse_deny_reason,
                          &no_predicate,
                          &bad_json]
                         (string property, const auto& parse_rule_or_group)
        -> vector<rule>
      {
        // enter: after name
        // leave: after end_object

        vector<rule> res;

        p.next_expect (event::begin_object);

        optional<predicate> pred;
        optional<string> deny_reason;

        string what (property + " rule group");
        while (p.next_expect (event::name, event::end_object))
        {
          const string& n (p.name ());

          if (n.compare (0, 6, "match-") == 0)
            parse_predicate (pred, what);
          else if (n == "deny-reason")
            parse_deny_reason (deny_reason, what);
          else
          {
            vector<rule> rs (parse_rule_or_group (parse_rule_or_group));

            res.insert (res.end (),
                        make_move_iterator (rs.begin ()),
                        make_move_iterator (rs.end ()));
          }
        }

        if (!pred)
          no_predicate (what);

        if (res.empty ())
          bad_json ("no rules in " + what);

        condition cond {move (property), move (*pred)};

        for (rule& r: res)
        {
          bool last (&r == &res.back ());

          r.conditions.insert (r.conditions.begin (),
                               last ? move (cond) : cond);

          if (deny_reason && r.status == status::deny && !r.reason)
            r.reason = last ? move (*deny_reason) : *deny_reason;
        }

        return res;
      };

      // Parse a rule, if the current member name starts with deny- or
      // allow-, and a rule group otherwise.
      //
      //
      auto parse_rule_or_group = [&p,
                                  &parse_rule,
                                  &verify_property_name,
                                  &parse_group]
                                  (const auto& parse_rule_or_group)
        -> vector<rule>
      {
        // enter: after name
        // leave: after end_object

        const string& n (p.name ());

        optional<status> s (n.compare (0, 5, "deny-")  == 0 ? status::deny  :
                            n.compare (0, 6, "allow-") == 0 ? status::allow :
                            optional<status> ());

        if (s)
        {
          string property (n, *s == status::deny ? 5 : 6);
          verify_property_name (property);
          return vector<rule> ({parse_rule (*s, move (property))});
        }
        else
        {
          verify_property_name (n);
          return parse_group (n, parse_rule_or_group);
        }
      };

      // Parse the rules/groups.
      //
      vector<rule> res;

      p.next_expect (event::begin_object);

      while (p.next_expect (event::name, event::end_object))
      {
        vector<rule> rs (parse_rule_or_group (parse_rule_or_group));

        res.insert (res.end (),
                    make_move_iterator (rs.begin ()),
                    make_move_iterator (rs.end ()));
      }

      return res;
    }

    vector<rule>
    parse_rules (const path& f, const strings& vps)
    {
      ifdstream is (f);
      vector<rule> res (parse_rules (is, f.string (), vps));
      is.close (); // Throws on failure.
      return res;
    }

    optional<authorize_result>
    authorize (const vector<property>& ps, const vector<rule>& rs)
    {
      for (const rule& r: rs)
      {
        bool match (true);

        // At least 1 condition should be present.
        //
        assert (!r.conditions.empty ());

        for (const condition& c: r.conditions)
        {
          // nullopt - The properties list doesn't contain the property
          //           referred to by the condition.
          //
          // false   - For all the values of the property referred to by the
          //           condition, the predicate evaluates to false.
          //
          // true    - There is a value of the property referred to by the
          //           condition, for which the predicate evaluates to true.
          //
          optional<bool> pm;

          const string& cn (c.property_name);
          const predicate& cp (c.predicate);

          for (const property& p: ps)
          {
            if (cn == p.name)
            {
              if (cp (p.value))
              {
                pm = true;
                break;
              }
              else if (!pm)
                pm = false;
            }
          }

          if (!pm)
            throw invalid_argument (cn + " is required for authorization");

          if (!*pm)
          {
            match = false;
            break;
          }
        }

        if (match)
          return authorize_result {r.status, r.reason};
      }

      return nullopt;
    }

    // predicate
    //
    predicate::
    predicate (predicate&& p) noexcept
        : type (p.type)
    {
      switch (type)
      {
      case predicate_type::regex:
        {
          new (&regex) regex_type (move (p.regex));
          break;
        }
      case predicate_type::wildcard:
        {
          new (&wildcard) string (move (p.wildcard));
          break;
        }
      }
    }

    predicate::
    predicate (const predicate& p)
        : type (p.type)
    {
      switch (type)
      {
      case predicate_type::regex:
        {
          new (&regex) regex_type (p.regex);
          break;
        }
      case predicate_type::wildcard:
        {
          new (&wildcard) string (p.wildcard);
          break;
        }
      }
    }

    predicate& predicate::
    operator= (predicate&& p) noexcept
    {
      if (this != &p)
      {
        this->~predicate ();
        new (this) predicate (move (p));
      }
      return *this;
    }

    predicate& predicate::
    operator= (const predicate& p)
    {
      if (this != &p)
        *this = predicate (p); // Reduce to move-assignment.

      return *this;
    }

    predicate::
    ~predicate ()
    {
      switch (type)
      {
      case predicate_type::regex: regex.~regex_type (); break;
      case predicate_type::wildcard: wildcard.~string (); break;
      }
    }

    bool predicate::
    operator() (const string& v) const
    {
      switch (type)
      {
      case predicate_type::regex:
        {
          return regex_match (v, regex);
        }
      case predicate_type::wildcard:
        {
          return path_match (v, wildcard);
        }
      }

      assert (false); // Shouldn't be here.
      return false;
    }
  }
}
