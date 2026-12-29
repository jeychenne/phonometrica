Arrays
======

An ``Array`` contains numbers in one or two dimensions. The numeric columns of a dataset and the results of many measurements are arrays.

.. code:: phon

    var f0 = @[112, 118, 121]        # one dimension
    var m = @[1, 2; 3, 4]            # two rows and two columns

    print(f0[1])                     # 112
    print(m[2, 1])                   # 3 (second row, first column)
    f0[-1] = 125                     # modifies the last value

Positions start at 1, and negative numbers count from the end. A ``for`` loop goes through the values of an array in one dimension. With two variables, the first one is the position:

.. code:: phon

    var f0 = @[112, 118, 121]
    for i, x in f0 do
        print(i, x)
    end

An array in two dimensions cannot be used directly in a loop. Go through the positions of its rows, for instance, and take each row with ``m[i, :]``.

A colon selects a part of an array. The first and the last positions are included, and a position that is not given stands for the beginning or the end. In two dimensions, there is one index or one selection for the rows, and another one for the columns:

.. code:: phon

    var f0 = @[112, 118, 121, 125]
    var m = @[1, 2, 3; 4, 5, 6]

    print(f0[2:3])                   # [118, 121]
    print(m[:, 1])                   # [1, 4] (first column)
    print(m[2, :])                   # [4, 5, 6] (second row)
    print(m[:, 2:3])                 # [2, 3; 5, 6]

Such a part can be modified, either with a single number, which replaces all its values, or with an array of the same dimensions. A row or a column has only one dimension:

.. code:: phon

    m[:, 1] = @[10, 40]              # modifies the first column
    m[2, 2:3] = 0                    # modifies two values of the second row
    print(m)                         # [10, 2, 3; 40, 0, 0]

    m[1, 2] += 5                     # adds 5 to one value
    m[:, 3] *= 10                    # multiplies the third column by 10
    print(m)                         # [10, 7, 30; 40, 0, 0]


Creation
--------

.. function:: Array(list as List)

Creates an array from a list of numbers. The value ``null`` becomes a missing value (``nan``), and any other value causes an error. A list of lists of the same length gives an array in two dimensions, in which each list is a row.

.. code:: phon

    print(Array([112, null, 121]))        # [112, nan, 121]
    print(Array([[1, 2], [3, 4]]))        # [1, 2; 3, 4]

Together with a list between square brackets, this function selects or transforms the values of an array. For example, the following line leaves out the missing values:

.. code:: phon

    var known = Array([x for x in @[300, nan, 500] if not is_nan(x)])

------------

.. function:: zeros(m [, n])
              ones(m [, n])

Create an array with ``m`` values, or with ``m`` rows and ``n`` columns, that contains only 0 or only 1.

------------

.. function:: linspace(first as Number, last as Number, n as Integer)

Creates an array of ``n`` equally spaced values from ``first`` to ``last``, which are both included and exact. For example, ``linspace(0, 1, 5)`` is ``@[0, 0.25, 0.5, 0.75, 1]``.


Dimensions
----------

.. function:: len(array as Array)

Returns the total number of values.

------------

.. function:: ndim(array as Array)

Returns the number of dimensions (1 or 2).

------------

.. function:: nrow(array as Array)
              ncol(array as Array)

Return the number of rows and of columns. If there is only one dimension, the number of columns is 1.

------------

.. function:: transpose(array as Array)

Returns the array in which the rows have become the columns. An array in one dimension gives a single row.


Calculation
-----------

.. function:: min(array as Array)
              max(array as Array)

Return the smallest or the largest value. Missing values (``nan``) are ignored.

------------

.. function:: diff(array as Array)

Returns the differences between successive values, for example ``@[3, 5]`` for ``@[1, 4, 9]``. In two dimensions, the differences are calculated between successive rows.

------------

.. function:: clear(ref array as Array)

Replaces all the values with 0.

The following functions apply to each value, and return a new array: ``abs``, ``sqrt``, ``exp``, ``log``, ``log2``, ``log10``, ``sin``, ``cos``, ``tan``, ``asin``, ``acos``, ``atan``, ``round``, ``floor``, ``ceil`` and the :ref:`conversions of frequencies <sound-type>`, such as ``hertz_to_bark``. Functions such as ``mean``, ``std``,
``median`` and ``quantile`` are described in :ref:`statistics-type`. Not all of them ignore missing values.
