// Globals outside of main.swift are lazily initialized on first access.
public class C {
  var x = 42
}

public var g = C()
