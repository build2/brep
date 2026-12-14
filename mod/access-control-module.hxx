// file      : mod/access-control-module.hxx -*- C++ -*-
// license   : MIT; see accompanying LICENSE file

#ifndef MOD_ACCESS_CONTROL_MODULE_HXX
#define MOD_ACCESS_CONTROL_MODULE_HXX

#include <libbrep/types.hxx>
#include <libbrep/utility.hxx>

#include <mod/access-control.hxx>

// Base class for modules that authorize the requests.
//
// Specifically, it loads authorization rules and provides the authorization
// function. Note that the rules from the same file are shared across multiple
// modules once loaded.
//
namespace brep
{
  class access_control_module
  {
  protected:

    // Parse the authorization rules file. Optionally, verify that the
    // property names specified for the rules belong to the specified
    // list. Throw std::runtime_error on parsing error and std::system_error
    // on reading error.
    //
    void
    init (const path&, const strings& valid_properties = {});

    // Authorize the request using the loaded rules. See
    // access_control::authorize() for details on the result and exceptions
    // semantics.
    //
    optional<access_control::authorize_result>
    authorize (const vector<access_control::property>& request_preoperties);

  protected:
    shared_ptr<const vector<access_control::rule>> access_control_rules_;
  };
}

#endif // MOD_ACCESS_CONTROL_MODULE_HXX
