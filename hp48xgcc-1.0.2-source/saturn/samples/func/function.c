
extern int external (int);

int (*function) (int) = external;

int
main ()
{
  return function (37);
}

