Arrays
======

An ``Array`` contains numbers in one or two dimensions. The numeric columns of a dataset and the results of many measurements are arrays.

.. code:: phon

    var f0 = @[112, 118, 121]        # one dimension
    var m = @[1, 2; 3, 4]            # two rows and two columns

    print(f0[1])                     # 112
    print(m[2, 1])                   # 3 (second row, first column)
    f0[-1] = 125                     # modifies the last value

Positions start at 1, and negative numbers count from the end. An array cannot be used directly in a ``for`` loop: go through the positions instead.

.. code:: phon

    var f0 = @[112, 118, 121]
    for i = 1 to len(f0) do
        print(f0[i])
    end


Creation
--------

.. function:: zeros(m [, n])
              ones(m [, n])

Create an array with ``m`` values, or with ``m`` rows and ``n`` columns, that contains only 0 or only 1.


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


Calculation
-----------

.. function:: min(array as Array)
              max(array as Array)

Return the smallest or the largest value. Missing values (``nan``) are ignored.

------------

.. function:: clear(ref array as Array)

Replaces all the values with 0.

The following functions apply to each value, and return a new array: ``abs``, ``sqrt``, ``exp``, ``log``, ``sin``, ``cos``, ``floor``, ``ceil`` and the :ref:`conversions of frequencies <sound-type>`, such as ``hertz_to_bark``. Functions such as ``mean``, ``std``,
``median`` and ``quantile`` are described in :ref:`statistics-type`. Not all of them ignore missing values.
