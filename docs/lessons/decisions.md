## One branching statement

Everything branches with `WHEN`:

```ez
SET temp TO 21;

WHEN temp >= 30 THEN
  SHOW "hot";
OTHERWISE
  SHOW "mild";
END;
```

The condition must be a `YESNO`. There is no truthiness and no implicit conversion from numbers:

```ez
WHEN temp THEN       -- compile error: WHEN needs a YESNO condition, not INTEGER
  SHOW "no";
END;
```

## Nested decisions

There is no `ELSE IF` keyword. Nest another `WHEN` inside the `OTHERWISE` branch instead:

```ez
SET temp TO 21;

WHEN temp >= 30 THEN
  SHOW "hot";
OTHERWISE
  WHEN temp >= 18 THEN
    SHOW "nice";
  OTHERWISE
    WHEN temp >= 5 THEN
      SHOW "cold";
    OTHERWISE
      SHOW "freezing";
    END;
  END;
END;
```

```console
nice
```

It looks a little deep, but the shape is consistent: every branch opens with `WHEN ... THEN` and closes with `END;`.

## Combine conditions

`AND`, `OR` and `NOT` work exactly as you would expect:

```ez
SET age TO 20;
SET has_ticket TO YES;

WHEN age >= 18 AND has_ticket THEN
  SHOW "come in";
OTHERWISE
  SHOW "not this time";
END;
```

## Variables and branches

Each branch is its own block. A variable created inside a branch does not exist after it ends:

```ez
WHEN YES THEN
  SET local TO 1;
END;

SHOW local;       -- compile error: unknown variable 'local'
```

Assigning to an existing outer variable works as expected:

```ez
SET total TO 0;
WHEN YES THEN
  SET total TO 42;
END;
SHOW total;       -- 42
```

That is enough to build a small classifier:

```ez
SET score TO 87;

WHEN score >= 90 THEN
  SHOW "A";
OTHERWISE
  WHEN score >= 80 THEN
    SHOW "B";
  OTHERWISE
    WHEN score >= 70 THEN
      SHOW "C";
    OTHERWISE
      SHOW "keep practising";
    END;
  END;
END;
```

> **Try it:** extend the classifier with an `F` grade below 60, then try removing one `END;` and see what the compiler says.
