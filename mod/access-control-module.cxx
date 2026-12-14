#include <mod/access-control-module.hxx>

#include <map>
#include <sstream>

#include <libbutl/utility.hxx> // throw_generic_error()

#include <libbutl/json/parser.hxx> // json::invalid_json_input

#include <mod/access-control.hxx>

namespace brep
{
  using namespace std;
  using namespace butl;

  // Return pointer to the shared access control rules instance, creating one
  // on the first call. Pass through the potential exception thrown by the
  // underlying access_control::parse_rules() call.
  //
  // Note: not thread-safe.
  //
  static shared_ptr<const vector<access_control::rule>>
  shared_access_control_rules (const path& p, const strings& vps)
  {
    using rules_type = vector<access_control::rule>;

    static map<path, weak_ptr<rules_type>> rules;

    auto i (rules.find (p));
    if (i != rules.end ())
    {
      if (shared_ptr<rules_type> r = i->second.lock ())
        return r;
    }

    shared_ptr<rules_type> r (
      make_shared<rules_type> (access_control::parse_rules (p, vps)));

    rules[p] = r;
    return r;
  }

  void access_control_module::
  init (const path& p, const strings& vps)
  {
    try
    {
      access_control_rules_ = shared_access_control_rules (p, vps);
    }
    catch (const json::invalid_json_input& e)
    {
      ostringstream os;
      os << e.name << ':' << e.line << ':' << e.column << ": error: " << e;
      throw runtime_error (os.str ());
    }
    catch (const io_error& e)
    {
      // Enrich the error description.
      //
      ostringstream os;
      os << "unable to read access control rules '" << p << "': " << e;
      throw_generic_error (EIO, os.str ().c_str ());
    }
  }

  optional<access_control::authorize_result> access_control_module::
  authorize (const vector<access_control::property>& properties)
  {
    // init() should have been called.
    //
    assert (access_control_rules_ != nullptr);

    return access_control::authorize (properties, *access_control_rules_);
  }
}
