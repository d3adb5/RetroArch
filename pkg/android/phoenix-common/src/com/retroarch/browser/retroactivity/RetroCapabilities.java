/*  RetroArch - A frontend for libretro.
 *
 *  RetroArch is free software: you can redistribute it and/or modify it under the terms
 *  of the GNU General Public License as published by the Free Software Foundation,
 *  either version 3 of the License, or (at your option) any later version.
 *
 *  RetroArch is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY;
 *  without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR
 *  PURPOSE.  See the GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License along with RetroArch.
 *  If not, see <http://www.gnu.org/licenses/>.
 */
package com.retroarch.browser.retroactivity;

/* What a peer app declares (retroid-client's CAPABILITIES.md): meta-data
 * "name:N name:N ...", a bare name = 1, anything malformed ignored. */
final class RetroCapabilities
{
  static final String META_DATA = "local.retroid.capabilities";

  private RetroCapabilities() {}

  /* The declared level of name in value, 0 when not declared. */
  static int level(String value, String name)
  {
    int best = 0;
    if (value == null)
      return 0;
    for (String token : value.trim().split("\\s+"))
    {
      int colon = token.indexOf(':');
      String n  = colon < 0 ? token : token.substring(0, colon);
      int level = 1;
      if (colon >= 0)
      {
        String num = token.substring(colon + 1);
        if (num.isEmpty() || num.length() > 9 || !num.matches("[0-9]+"))
          continue;
        level = Integer.parseInt(num);
      }
      if (n.equalsIgnoreCase(name) && level > best)
        best = level;
    }
    return best;
  }
}
