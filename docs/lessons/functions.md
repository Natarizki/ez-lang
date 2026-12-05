## MAKE a function

```ez
MAKE add WITH a INTEGER, b INTEGER AS INTEGER
  GIVE a + b;
END;

SHOW add(2, 3);       -- 5
```

The shape is always:

```text
MAKE name WITH parameters AS return_type
  ...
END;
```

`GIVE` returns a value immediately. A function can have several `GIVE` statements, and only the one that runs matters.

## Types can be inferred

Annotations are optional. The checker figures out parameters from the calls and the return type from `GIVE`:

```ez
MAKE twice WITH x
  GIVE x * 2;
END;

SHOW twice(21);       -- 42
```

Add annotations when the type cannot be inferred, when a recursive function needs a stable signature, or when you simply want the documentation.

## Functions without a return value

Omit `AS` and use `DO` to call a function for its side effects:

```ez
MAKE greet WITH name TEXT
  SHOW "Hello, " + name + "!";
END;

DO greet("Ada");
```

A function with no `GIVE` returns `NOTHING`. `DO` evaluates an expression and discards the result, which is the natural way to call it.

## Recursion

Functions can call themselves:

```ez
MAKE fact WITH n INTEGER AS INTEGER
  WHEN n <= 1 THEN
    GIVE 1;
  OTHERWISE
    GIVE n * fact(n - 1);
  END;
END;

SHOW fact(5);         -- 120
```

The `AS INTEGER` annotation makes the recursive signature obvious to both the reader and the checker.

Another classic:

```ez
MAKE fib WITH n INTEGER AS INTEGER
  WHEN n < 2 THEN
    GIVE n;
  OTHERWISE
    GIVE fib(n - 1) + fib(n - 2);
  END;
END;

SHOW fib(10);         -- 55
```

## Scope

Functions see their parameters and local variables only. Top-level variables are **not** visible inside a function. Pass what you need as parameters:

```ez
SET tax TO 0.2;

MAKE total WITH price DECIMAL AS DECIMAL
  GIVE price + price * tax;   -- compile error: unknown variable 'tax'
END;
```

That restriction keeps functions predictable and makes the generated C simple.

> **Try it:** write `is_even(n)` without loops. Use `WHEN n = 0 THEN GIVE YES;` as the base case and recurse with `n - 1`.
