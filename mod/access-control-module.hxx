// file      : mod/access-control-module.hxx -*- C++ -*-
// license   : MIT; see accompanying LICENSE file

#ifndef MOD_ACCESS_CONTROL_MODULE_HXX
#define MOD_ACCESS_CONTROL_MODULE_HXX

#include <libbrep/types.hxx>
#include <libbrep/utility.hxx>

#include <mod/access-control.hxx>

namespace brep
{
  class access_control_module
  {
  protected:

    // @@
    //
    void
    init (const path& access_control_rules,
          const strings& valid_properties = {});

    optional<access_control::authorize_result>
    authorize (const vector<access_control::property>&);

  protected:

    shared_ptr<const vector<access_control::rule>> access_control_rules_;
  };
}

#endif // MOD_ACCESS_CONTROL_MODULE_HXX
