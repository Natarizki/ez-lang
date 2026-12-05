## A record type

`CREATE TYPE` declares a fixed set of named scalar fields:

```ez
CREATE TYPE point (x INTEGER, y INTEGER);
```

The type name is also the constructor:

```ez
SET p TO point(3, 4);

SHOW p;             -- point { x = 3, y = 4 }
SHOW p.x;           -- 3
SHOW p.y;           -- 4
```

Assign a field with `SET value.field TO expression;`:

```ez
SET p.x TO 10;
SHOW p;             -- point { x = 10, y = 4 }
```

Fields may be `INTEGER`, `DECIMAL`, `TEXT` or `YESNO`. Lists, tables and other objects cannot be fields yet.

## Methods

A method is a function attached to a type. Define it with `MAKE type.method`; inside the body, `SELF` is the receiver.

```ez
MAKE point.move WITH dx INTEGER, dy INTEGER
  SET SELF.x TO SELF.x + dx;
  SET SELF.y TO SELF.y + dy;
END;

MAKE point.length AS DECIMAL
  GIVE SQRT(SELF.x * SELF.x + SELF.y * SELF.y);
END;

SET p TO point(3, 4);

DO p.move(1, 2);
SHOW p;             -- point { x = 4, y = 6 }
SHOW p.length();    -- 7.21110255092798
```

Methods can take parameters, return values, and even return another object:

```ez
MAKE point.shifted WITH dx INTEGER AS point
  GIVE point(SELF.x + dx, SELF.y);
END;

SET q TO p.shifted(10);
SHOW q;             -- point { x = 14, y = 6 }
```

## Objects are references

Unlike integers and text, an object variable points at a shared value:

```ez
SET a TO point(1, 1);
SET b TO a;

DO b.move(2, 3);

SHOW a;             -- point { x = 3, y = 4 }
SHOW b;             -- point { x = 3, y = 4 }
```

There is one `point`, with two names. This is what makes methods that mutate `SELF` useful.

## Limits

- No inheritance, interfaces or polymorphism.
- Object fields are scalar only.
- Objects do not support equality, ordering, arithmetic or `CAST`.
- A function declared to return an object but reaching no `GIVE` returns a null object; using it raises the catchable runtime error `null object`.

> **Try it:** declare `rectangle(width, height)` with methods `area()` and `scale(factor)`. Create one, scale it, and print the new dimensions and area.
