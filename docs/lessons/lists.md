## A list is a sequence

```ez
SET xs TO [3, 1, 2];

SHOW COUNT(xs);            -- 3
SHOW xs[0];                -- 3
SHOW xs[COUNT(xs) - 1];    -- 2
SHOW xs;                   -- [3, 1, 2]
```

Indexing starts at `0`. An index outside `0 .. COUNT(xs) - 1` is a runtime error that `TRY` can catch.

## Growing and changing

`ADD value TO list;` appends:

```ez
ADD 4 TO xs;
SHOW xs;                   -- [3, 1, 2, 4]
```

`SET list[i] TO value;` replaces an existing element:

```ez
SET xs[1] TO 40;
SHOW xs;                   -- [3, 40, 2, 4]
```

Assigning past the end is an error. Use `ADD` to grow a list, and `SET` only to change a slot that already exists.

## FOR EACH over a list

```ez
SET names TO ["Ada", "Grace", "Linus"];

FOR EACH name IN names
  SHOW "Hello, " + name + "!";
END;
```

The loop variable is a copy of each element; changing it does not change the list. To mutate elements, use an index:

```ez
FOR EACH i FROM 0 TO COUNT(names) - 1
  SET names[i] TO UPPER(names[i]);
END;

SHOW names;                -- [ADA, GRACE, LINUS]
```

## Empty lists and element types

An empty list takes its element type from the first `ADD`:

```ez
SET names TO [];
ADD "Ada" TO names;
ADD "Bob" TO names;
SHOW names;                -- [Ada, Bob]
```

A list has one element type. Numeric lists may mix `INTEGER` and `DECIMAL`, which makes a `LIST OF DECIMAL`. Mixing text and numbers is a compile error.

## Lists in functions

Use `LIST OF <type>` for parameters and return values:

```ez
MAKE range WITH a INTEGER, b INTEGER AS LIST OF INTEGER
  SET out TO [];
  FOR EACH i FROM a TO b
    ADD i TO out;
  END;
  GIVE out;
END;

SHOW range(1, 4);          -- [1, 2, 3, 4]
SHOW COUNT(range(1, 100)); -- 100
```

And a reducer:

```ez
MAKE total WITH nums LIST OF INTEGER AS INTEGER
  SET sum TO 0;
  FOR EACH n IN nums
    SET sum TO sum + n;
  END;
  GIVE sum;
END;

SHOW total([10, 20, 30]);  -- 60
```

Lists are mutable and passed by reference, so a function can change the caller's list with `ADD` or `SET`.

## Limits

- Nested lists are not supported.
- `ASK` cannot read into a list.
- There is no `REMOVE` builtin. To delete an element, build a new list without it (ezdo does exactly this in lesson 16).

> **Try it:** build a list of the squares from 1 to 10, then print only the even squares using `MOD`.
