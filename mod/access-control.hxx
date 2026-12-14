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
    // match-<predicate-type>: <predicate-value>
    //
    enum class predicate_type
    {
      regex,
      wildcard,
      number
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
        uint64_t number;
      };

      explicit
      predicate (regex_type re)
          : type (predicate_type::regex), regex (move (re)) {}

      explicit
      predicate (string wc)
          : type (predicate_type::wildcard), wildcard (move (wc)) {}

      explicit
      predicate (uint64_t num)
          : type (predicate_type::number), number (num) {}

      predicate (predicate&&) noexcept;
      predicate (const predicate&);
      predicate& operator= (predicate&&) noexcept;
      predicate& operator= (const predicate&);

      ~predicate ();

      // Evaluate predicate for the specified value. Can throw
      // std::invalid_argument (number type) or butl::regex::regex_error
      // (regex type).
      //
      bool
      operator() (const string&) const;
    };

    // Authorization condition.
    //
    // [...]<property>: { match-<predicate-type>: <predicate-value> }
    //
    struct condition
    {
      string property_name;
      access_control::predicate predicate;
    };

    // Authorization rule.
    //
    // allow-<property>: { match-<predicate-type>: <predicate-value> }
    // deny-<property>:  { match-<predicate-type>: <predicate-value> [deny-reason: '<reason>']}
    //
    enum class status
    {
      allow,
      deny
    };

    string
    to_string (status);

    class rule
    {
    public:
      access_control::status status;

      // One or more authorization conditions with the "and" semantics.
      //
      vector<condition> conditions;

      // Reason for the rule status. Currently, may or may not be present for
      // the deny status only.
      //
      // Note that in the future we may allow reason to be present for other
      // statuses as well. It may be used for tracing/logging, etc.
      //
      optional<string> reason;

      rule (access_control::status s, vector<condition> cs, optional<string> r)
          : status (s),
            conditions (move (cs)),
            reason (move (r)) {}
    };

    // Parse authorization rules, specified using the JSON5E format (see
    // libstud-json documentation for details on JSON5E). If any valid
    // properties are specified as an argument, then also verify that the
    // property names specified for the rules and their groups belong to this
    // list. Throw butl::json::invalid_json_input on the parsing error and, if
    // the stream exceptions are enabled, brep::io_error on the reading error
    // (see libbutl JSON parser for details on the potential exceptions).
    //
    // The authorization rules file/stream contains a newline separated list
    // of rules and rule groups. A rule group contains rules and/or other rule
    // groups, which specify common attributes for the nested rules
    // (authorization condition, etc). Each rule and group is represented by
    // an object member in the JSON5E based notation. Specifically, the
    // notation is as follows:
    //
    // rules-file:
    //   *(rule-or-group)
    //
    // rule-or-group: allow-rule|deny-rule|rule-group
    //
    // allow-rule: 'allow-'<property> ':' '{' predicate '}'
    // deny-rule:  'deny-'<property>  ':' '{' predicate [sep deny-reason] '}'
    //
    // predicate: match-regex|match-wildcard|match-number
    //
    // match-regex:    'match-regex'    ':' <regex>
    // match-wildcard: 'match-wildcard' ':' <wildcard>
    // match-number:   'match-number'   ':' <uint64>
    //
    // deny-reason: 'deny-reason' ':' <string>
    //
    // rule-group: <property> ':' '{' predicate [sep deny-reason] (sep rule-or-group)+ '}'
    //
    // sep: ',' | <newline>
    //
    // Here is an example of a valid rules file:
    //
    // allow-repository: {match-regex: 'https://git.example.com/cgit/foo/bar/.*'}
    //
    // deny-repository: {
    //   match-regex: 'https://git.example.com/cgit/foo/.+'
    //   deny-reason: 'policy violation'}
    //
    // deny-user-agent: {match-wildcard: '*scraper*', deny-reason: 'scraper bot'}
    //
    // user-agent: {
    //   match-wildcard: '*AI*'
    //   deny-reason: 'AI bot'
    //   deny-repository: {match-wildcard: 'https://git.example.com/cgit/math*'}
    //   deny-repository: {match-wildcard: 'https://git.example.com/cgit/lab*'}
    // }
    //
    // Notes:
    //
    // - The <property> terminal denotes the name of a request property,
    //   meaningful for a specific module. It is a valid JSON5E member name,
    //   excluding the ambiguous ones (deny-*, allow-*, match-*, reason).
    //
    // - Each rule and rule group defines the match condition, which is a pair
    //   of the request property name (<property>) and the predicate to be
    //   evaluated for the property value (match-*).
    //
    // - While parsing, each rule group is expanded into the list of rules it
    //   contains, recursively. The resulting rules contain their own
    //   conditions plus conditions of all their enclosing groups. If a deny
    //   rule doesn't specify a reason, then the one specified in the most
    //   nested enclosing group, if present, is used for this rule.
    //
    vector<rule>
    parse_rules (const path&, const strings& valid_properties = {});

    vector<rule>
    parse_rules (istream&,
                 const string& name,
                 const strings& valid_properties = {});

    // Request authorization.
    //
    struct property
    {
      string name;
      string value;
    };

    // Return the status and reason of the first authorization rule which
    // matches the specified request properties. Return nullopt if no rule has
    // matched. Throw std::invalid_argument if some property referred to by
    // some rule condition is not present in the passed properties list or
    // some property may not be matched (invalid value representation, match
    // complexity exceeds implementation limit, etc).
    //
    // Note that a rule matches the request properties, if all its conditions
    // evaluate to true for these properties.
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
