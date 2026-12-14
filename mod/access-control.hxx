// file      : mod/access-control.hxx -*- C++ -*-
// license   : MIT; see accompanying LICENSE file

#ifndef MOD_ACCESS_CONTROL_HXX
#define MOD_ACCESS_CONTROL_HXX

#include <libbutl/regex/regex.hxx>

#include <libbrep/types.hxx>
#include <libbrep/utility.hxx>

namespace brep
{
  namespace access_control
  {
    // Authorization predicate.
    //
    // match-*: '...'
    //
    enum class predicate_type
    {
      regex,
      wildcard
    };

    class predicate
    {
    public:
      using regex_type = butl::regex::regex;

      predicate_type type;

      union
      {
        regex_type regex;
        string wildcard;
      };

      explicit
      predicate (regex_type re)
          : type (predicate_type::regex), regex (move (re)) {}

      explicit
      predicate (string wc)
          : type (predicate_type::wildcard), wildcard (move (wc)) {}

      predicate (predicate&&) noexcept;
      predicate (const predicate&);
      predicate& operator= (predicate&&) noexcept;
      predicate& operator= (const predicate&);

      ~predicate ();

      bool
      operator() (const string&) const;
    };

    // Authorization condition.
    //
    // ...<property>: { match-*: '...'}
    //
    struct condition
    {
      string property_name;
      access_control::predicate predicate;
    };

    // Authorization rule.
    //
    // allow-<property>: { match-*: '...' }
    // deny-<property>:  { match-*: '...' [deny-reason: '...']}
    //
    enum class status
    {
      allow,
      deny
    };

    class rule
    {
    public:
      access_control::status status;

      // One or more conditions with the "and" semantics.
      //
      vector<condition> conditions;

      // May or may not be present for the deny status.
      //
      optional<string> reason;

      rule (access_control::status s,
            vector<condition> cs,
            optional<string> r)
          : status (s),
            conditions (move (cs)),
            reason (move (r)) {}
    };

    // Parse authorization rules specified using the JSON5E notation. If any
    // valid properties are specified as an argument, then also verify that
    // the property names specified for the rules and their groups belong to
    // this list. Throw json::invalid_json_input on the parsing error and
    // brep::io_error on the reading error.
    //
    // The authorization rules file is a newline separated list of the rules
    // and rule groups. A rule group may contain rules and other rule groups,
    // specifying common attributes for the nested rules (authorization
    // conditions, etc). Each rule and group is represented as an object
    // member in the JSON5E notation (see libstud-json documentation for the
    // details of this notation).
    //
    // rules-file:
    //   *(rule-or-group)
    //
    // rule-or-group: rule|rule-group
    //
    // rule: deny-rule|allow-rule
    //
    // deny-rule:  'deny-'<property>  ':' '{' predicate deny-reason? '}'
    // allow-rule: 'allow-'<property> ':' '{' predicate '}'
    //
    // predicate: match-regex|match-wildcard
    //
    // match-regex:    'match-regex'    ':' "<regex>"
    // match-wildcard: 'match-wildcard' ':' "<wildcard>"
    //
    // deny-reason: 'deny-reason' ':' "<string>"
    //
    // rule-group: <property> ':' '{' predicate deny-reason? rule-or-group* '}'
    //
    // Here is an example of the valid rules file:
    //
    // deny-repository: {match-regex: "...", deny-reason: "policy violation"}
    // allow-repository: {match-regex: "..."}
    // repository: {
    //   match-regex: "..."
    //   deny-reason: "AI bot"
    //   deny-user-agent: {match-wildcard: "...", deny-reason: "scraper bot"}
    //   deny-user-agent: {match-wildcard: "..."}
    // }
    //
    // Notes:
    //
    // - <property> denotes request property meaningful for a specific request
    //   handler. It is a valid JSON5E member name, excluding the ambiguous
    //   ones (deny-*, allow-*, match-*, reason) and, potentially, the ones
    //   specified by the request handler.
    //
    // - Each rule and rule group must define the match condition, which is a
    //   pair of the request property name (<property>) and the mandatory
    //   predicate to be applied to the property value (match-*).
    //
    // - The file is parsed into the plain ordered list of rules, where a rule
    //   has its own condition plus the conditions of all the enclosing
    //   groups.
    //
    // - While parsing, each rule group is translated into the list of the
    //   rules it contains. The group's condition is injected into the list of
    //   conditions of each contained rule. If the group specifies the deny
    //   reason, then this reason is set for those contained deny rules, which
    //   do not specify the deny reason on their own.
    //
    vector<rule>
    parse_rules (const path&, const strings& valid_properties = {});

    vector<rule>
    parse_rules (istream&,
                 const string& name,
                 const strings& valid_properties = {});

    // Authorize request.
    //
    struct property
    {
      string name;
      string value;
    };

    // Throw invalid_argument if a property name from some rule conditions is
    // not present in the properties list.
    //
    struct authorize_result
    {
      access_control::status status;
      optional<string> reason;
    };

    optional<authorize_result>
    authorize (const vector<property>&, const vector<rule>&);
  };
}

#endif // MOD_ACCESS_CONTROL_HXX
