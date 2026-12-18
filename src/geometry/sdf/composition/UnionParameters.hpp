#pragma once

// Hard union is plain min(); it has no tunable parameters. The dedicated
// parameter type keeps every operation's settings independent and gives the
// compiler a stable variant alternative as new union modes are added.
struct UnionParameters {};
