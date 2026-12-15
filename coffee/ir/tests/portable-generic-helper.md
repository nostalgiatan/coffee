# Concrete helpers in portable generic call chains

A private helper can use `take` on one or more parameters when all its
parameters and its result are scalar (`int` or `bool`). This applies to
concrete functions as well as private scalar templates. The normal front
end checks the original parameter modes. The library carries scalar
values and no transfer mask for these parameters.

The [regression test](test_portable_generic_helper.cf) uses a concrete
helper between an exported function and a private generic instance.
The same template also produces a boolean instance. Only the export
appears in the descriptor. The three private signatures have distinct
boolean masks even though all have three parameters.

This rule does not extend to public `take int` or `take bool`, mutable
parameters, resources, or reference arguments. To read an `&int` in an
export and use the value in a generic call, pass `*x` as an integer.
Internal portable calls still require scalar arguments.
